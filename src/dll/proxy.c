/* dsound.dll の代理。本物の dsound.dll の関数へそのまま飛ばす。 */
#include <windows.h>

#define FUNCS(X) X(DirectSoundCreate) X(DirectSoundEnumerateA) X(DirectSoundEnumerateW) \
  X(DllCanUnloadNow) X(DllGetClassObject) X(DirectSoundCaptureCreate) \
  X(DirectSoundCaptureEnumerateA) X(DirectSoundCaptureEnumerateW) X(GetDeviceID) \
  X(DirectSoundFullDuplexCreate) X(DirectSoundCreate8) X(DirectSoundCaptureCreate8)

#define DECL(n) static FARPROC r_##n;
FUNCS(DECL)

void proxy_init(void)
{
    char path[MAX_PATH];
    HMODULE h;
    GetSystemDirectoryA(path, MAX_PATH);
    lstrcatA(path, "\\dsound.dll");
    h = LoadLibraryA(path);
    if (!h) return;
#define LOAD(n) r_##n = GetProcAddress(h, #n);
    FUNCS(LOAD)
}

#define STUB(n) __declspec(naked) void P_##n(void) { __asm { jmp dword ptr [r_##n] } }
FUNCS(STUB)
