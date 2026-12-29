#pragma once

#ifdef __MINGW32__
#include <windows.h>

#include <cfgmgr32.h>

namespace MinGWCompat
{
template <typename Function>
Function FromCfgMgr(const char* name)
{
  static const HMODULE module = LoadLibraryW(L"cfgmgr32.dll");
  return module ? reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(module, name))) :
                  nullptr;
}

inline CONFIGRET WINAPI RegisterNotification(PCM_NOTIFY_FILTER filter, PVOID context,
                                             PCM_NOTIFY_CALLBACK callback,
                                             PHCMNOTIFICATION notification)
{
  static const auto f =
      FromCfgMgr<decltype(&RegisterNotification)>("CM_Register_Notification");
  return f ? f(filter, context, callback, notification) : CR_CALL_NOT_IMPLEMENTED;
}

inline CONFIGRET WINAPI UnregisterNotification(HCMNOTIFICATION notification)
{
  static const auto f =
      FromCfgMgr<decltype(&UnregisterNotification)>("CM_Unregister_Notification");
  return f ? f(notification) : CR_CALL_NOT_IMPLEMENTED;
}

inline CONFIGRET WINAPI GetDeviceInterfaceProperty(LPCWSTR device_interface, const DEVPROPKEY* key,
                                                   DEVPROPTYPE* type, PBYTE buffer, PULONG size,
                                                   ULONG flags)
{
  static const auto f = FromCfgMgr<decltype(&GetDeviceInterfaceProperty)>(
      "CM_Get_Device_Interface_PropertyW");
  return f ? f(device_interface, key, type, buffer, size, flags) : CR_CALL_NOT_IMPLEMENTED;
}
}

#define CM_Register_Notification MinGWCompat::RegisterNotification
#define CM_Unregister_Notification MinGWCompat::UnregisterNotification
#define CM_Get_Device_Interface_Property MinGWCompat::GetDeviceInterfaceProperty
#endif
