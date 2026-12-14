#include "stm32f4xx.h"
#include "board_time.h"
#include "capture.h"
#include "key.h"
#include "link.h"
#include "pwm.h"

#include <math.h>


#define MOTOR_AUTO_DEMO     0
#define KEY_DUTY_STEP       100     /* 每按一次 10%: 100/1000 */
#define DUTY_MAX            1000
#define RPM_ERR_DIV         8       /* duty += err / RPM_ERR_DIV per 50 ms */

static int s_duty;
static int s_dir;           /* 1 forward, 2 reverse, 0 stop */
static int s_cmd_seen;
static int s_key_duty;      /* 按键本地占空比 0..1000 */
static int s_key_override;  /* 1 = 按键优先，忽略 6818 的 $SPD/$PWM */

static int iabs(int v)
{
    return (v < 0) ? -v : v;
}

static void motor_apply(int duty, int dir)
{
    if (duty < 0) {
        duty = 0;
    } else if (duty > DUTY_MAX) {
        duty = DUTY_MAX;
    }
    if (duty == 0) {
        dir = 0;
    }
    s_duty = duty;
    s_dir  = dir;
    Motor_Config((uint16_t)duty, (uint16_t)dir);
}

int main(void)
{
    uint32_t last;
    uint32_t t0;
    int      last_dir = 0;

    BoardTime_Init();
    PWM_Motor_Init();
    TIM8_Capture_Init();
    Link_Init();
    Key_Init();

    motor_apply(0, 0);
    Link_SendRpm(0, 0, 0, 0);

    last = BoardTime_Ms();
    t0   = last;

    while (1) {
        uint32_t now = BoardTime_Ms();

        Link_Poll();

        /*
         * 按键调速（开环占空比，每按一次 10%）：
         *   KEY1(PE3) = +10%
         *   KEY2(PE2) = -10%
         *   KEY0(PE4) = 停止
         * Key_Scan 返回值：1=KEY0，2=KEY1，3=KEY2。
         * 按键会接管当前输出，6818 之后发来的 $SPD 仍可覆盖。
         */
        {
            uint8_t key = Key_Scan();
            if (key != 0) {
                int duty = s_key_duty;

                if (key == 2) {                 /* KEY1: +10% */
                    duty += KEY_DUTY_STEP;
                } else if (key == 3) {          /* KEY2: -10% */
                    duty -= KEY_DUTY_STEP;
                } else if (key == 1) {          /* KEY0: stop */
                    duty = 0;
                }
                if (duty < 0) {
                    duty = 0;
                }
                if (duty > DUTY_MAX) {
                    duty = DUTY_MAX;
                }

                s_key_duty            = duty;
                s_key_override        = 1;
                g_link.duty           = (uint16_t)duty;
                g_link.open_loop      = (duty > 0) ? 1U : 0U;
                g_link.motor_en       = 0;
                g_link.target_rpm_x10 = 0;
                g_link.last_cmd_ms    = now;
                s_cmd_seen            = 1;
                if (duty == 0) {
                    s_duty = 0;
                }
            }
        }

        if ((uint32_t)(now - last) >= 50U) {
            int     measured;
            int     target = 0;
            int     duty_cmd = 0;   /* >=0: open loop, -1: closed loop */
            uint8_t flags = 0;
            float   rpm_f;

            last = now;

            if (g_link.rx_frames > 0) {
                s_cmd_seen = 1;
            }

            rpm_f    = Capture_IsAlive() ? Capture_GetRpm() : 0.0f;
            measured = (int)(rpm_f + 0.5f);

            if (s_key_override) {
                /*
                 * 按键已经接管：忽略 6818 周期发来的 $SPD，否则 KEY0 停止后
                 * 2 秒又会被 $SPD,150 重新启动。
                 */
                duty_cmd = s_key_duty;
            } else if (g_link.open_loop) {
                duty_cmd = (int)g_link.duty;
            } else if (g_link.motor_en) {
                target   = g_link.target_rpm_x10 / 10;
                duty_cmd = -1;
            } else if (!s_cmd_seen && MOTOR_AUTO_DEMO) {
                float t = (float)(now - t0) / 1000.0f;
                target   = 150 + (int)(90.0f * sinf(t * 0.7f));
                duty_cmd = -1;
            } else {
                duty_cmd = 0;
            }

            if (duty_cmd >= 0) {
                motor_apply(duty_cmd, (duty_cmd > 0) ? 1 : 0);
                last_dir = (duty_cmd > 0) ? 1 : 0;
            } else if (target == 0) {
                motor_apply(0, 0);
                last_dir = 0;
            } else {
                int ndir = (target > 0) ? 1 : 2;
                int tmag = iabs(target);

               
                if (ndir != last_dir && last_dir != 0 && measured > 8) {
                    motor_apply(0, 0);
                } else {
                    int err;
                    if (ndir != last_dir) {
                        s_duty = 0;
                    }
                    err = tmag - measured;
                    s_duty += err / RPM_ERR_DIV;
                    motor_apply(s_duty, ndir);
                    last_dir = ndir;
                }
            }

            if (s_duty > 0) {
                flags |= 0x01;
            }
            if (g_link.open_loop) {
                flags |= 0x08;
            }
            if (Capture_IsAlive()) {
                flags |= 0x04;
            }

            {
                int8_t sdir = 0;
                if (measured > 0) {
                    if (s_dir == 2 || (s_dir == 0 && last_dir == 2)) {
                        sdir = -1;
                    } else {
                        sdir = 1;
                    }
                }
                Link_SendRpm((sdir < 0) ? -measured : measured,
                             sdir, s_duty, flags);
            }

            Link_Tick(now);
        }
    }
}
