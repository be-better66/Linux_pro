import ctypes
import ctypes.wintypes as wt
import time

wlanapi = ctypes.windll.wlanapi


class GUID(ctypes.Structure):
    _fields_ = [
        ("Data1", wt.DWORD),
        ("Data2", wt.WORD),
        ("Data3", wt.WORD),
        ("Data4", ctypes.c_ubyte * 8),
    ]


class WLAN_INTERFACE_INFO(ctypes.Structure):
    _fields_ = [
        ("InterfaceGuid", GUID),
        ("strInterfaceDescription", ctypes.c_wchar * 256),
        ("isState", wt.DWORD),
    ]


class WLAN_INTERFACE_INFO_LIST(ctypes.Structure):
    _fields_ = [
        ("dwNumberOfItems", wt.DWORD),
        ("dwIndex", wt.DWORD),
        ("InterfaceInfo", WLAN_INTERFACE_INFO * 1),
    ]


handle = wt.HANDLE()
negotiated = wt.DWORD()
rc = wlanapi.WlanOpenHandle(2, None, ctypes.byref(negotiated), ctypes.byref(handle))
print("WlanOpenHandle", rc, "version", negotiated.value)
if rc != 0:
    raise SystemExit(1)

pp = ctypes.POINTER(WLAN_INTERFACE_INFO_LIST)()
rc = wlanapi.WlanEnumInterfaces(handle, None, ctypes.byref(pp))
print("WlanEnumInterfaces", rc)
if rc != 0:
    wlanapi.WlanCloseHandle(handle, None)
    raise SystemExit(1)

lst = pp.contents
print("interfaces", lst.dwNumberOfItems)
if lst.dwNumberOfItems == 0:
    wlanapi.WlanCloseHandle(handle, None)
    raise SystemExit(1)

guid = lst.InterfaceInfo[0].InterfaceGuid
print("interface", lst.InterfaceInfo[0].strInterfaceDescription)
rc = wlanapi.WlanScan(handle, ctypes.byref(guid), None, None, None)
print("WlanScan", rc)
time.sleep(5)
wlanapi.WlanCloseHandle(handle, None)
print("done")
