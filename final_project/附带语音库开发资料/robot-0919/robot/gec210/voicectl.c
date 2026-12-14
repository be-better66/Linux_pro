#include "common.h"

#define REC_CMD  "arecord -d3 -c1 -r16000 -traw -fS16_LE cmd.pcm"
#define PCM_FILE "./cmd.pcm"

//led控制
int led_ctrl(char num, char sta)
{ 
	int fd,ret;
	char led_ctrl[2];
	//打开led驱动
	fd = open("/dev/led_drv", O_RDWR);
	if(fd < 0)//判断是否出现问题，是否成功打开led驱动
	{
		perror("open led_drv");
		return -1;		
	}
    //控制led
	led_ctrl[1] = num; // 灯号 D9     8  9  10  
	led_ctrl[0] = sta; // 状态 1 开灯	0 关灯	
	ret = write(fd, led_ctrl, sizeof(led_ctrl));
	if(ret != 2)
	{
		perror("write");
	}
		
	close(fd);
}

int led_off()//关闭所有灯
{	
	led_ctrl(8,0);
	led_ctrl(9,0);
	led_ctrl(10,0);

}

int led_on()//开启所有灯
{	
	led_ctrl(8,1);
	led_ctrl(9,1);
	led_ctrl(10,1);

}

int main(int argc, char const *argv[]) //
{
	int id_num=0,num;
	if(argc != 2)
	{
		printf("Usage: %s <ubuntu-IP>\n", argv[0]);
		exit(0);
	}
	led_off();
	int sockfd = init_sock(argv[1]); //由命令行传入一个对方的IP 等效于socket+bind+listen+accept
	
	printf("waiting for result...\n");
	while(1)
	{
		// 1，调用arecord来录一段音频
		printf("input num to start REC in 3s...\n");
		scanf("%d",&num);
		
		//启动录音
		system(REC_CMD);

		// 2，将录制好的PCM音频发送给语音识别引擎
		send_pcm(sockfd, PCM_FILE);

		// 3，等待对方回送识别结果（字符串ID）
		xmlChar *id = wait4id(sockfd);
		if(id == NULL)
			continue;
		
		//将字符串的id转化成为整形的id
		id_num=atoi((char *)id);
		if(id_num == 999)
		{
			printf("bye-bye!\n");	
            break;
		}
		
		if(id_num == 2)
		{
			printf("hello!\n");
			led_on();	
		}
		if(id_num == 44)
		{
		   	system("aplay ~/abc.wav");
		}
		printf("id: %d\n",id_num);
	
	}
	close(sockfd);
	return 0;
}

