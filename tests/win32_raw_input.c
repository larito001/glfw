// Regression tests for Win32 raw input across cursor capture and recentering.
// Build against static GLFW.  Only the OS message/coordinate boundary is mocked;
// the production window procedure and cursor event delivery run unchanged.

#include "../src/internal.h"
#include <stdio.h>
#include <string.h>

static _GLFWwindow testWindow;
static RAWINPUT packet, rawBuffer;
static int failures, cursorEvents;
static int desktopX, desktopY;

static UINT testGetRawInputData(HRAWINPUT handle, UINT command, LPVOID data,
                               PUINT size, UINT headerSize);
static HANDLE testGetProp(HWND handle, LPCWSTR name);
static LONG_PTR testGetWindowLongPtr(HWND handle, int index);
static LRESULT testDefWindowProc(HWND handle, UINT message, WPARAM wp, LPARAM lp);
static int testGetSystemMetrics(int index);
static BOOL testScreenToClient(HWND handle, LPPOINT pos);
static BOOL testClientToScreen(HWND handle, LPPOINT pos);
static BOOL testSetCursorPos(int x, int y);
static BOOL testRegisterRawInputDevices(PCRAWINPUTDEVICE devices, UINT count,
                                       UINT size);

#define GetRawInputData testGetRawInputData
#define GetPropW testGetProp
#undef GetWindowLongPtr
#define GetWindowLongPtr testGetWindowLongPtr
#define DefWindowProcW testDefWindowProc
#define GetSystemMetrics testGetSystemMetrics
#define ScreenToClient testScreenToClient
#define ClientToScreen testClientToScreen
#define SetCursorPos testSetCursorPos
#define RegisterRawInputDevices testRegisterRawInputDevices
#include "../src/win32_window.c"

static UINT testGetRawInputData(HRAWINPUT handle, UINT command, LPVOID data,
                               PUINT size, UINT headerSize)
{
    *size = sizeof(packet);
    if (!data)
        return 0;
    memcpy(data, &packet, sizeof(packet));
    return sizeof(packet);
}

static HANDLE testGetProp(HWND handle, LPCWSTR name) { return &testWindow; }
static LONG_PTR testGetWindowLongPtr(HWND handle, int index) { return 0; }
static LRESULT testDefWindowProc(HWND handle, UINT message, WPARAM wp, LPARAM lp)
{ return 0; }
static BOOL testSetCursorPos(int x, int y) { return TRUE; }
static BOOL testRegisterRawInputDevices(PCRAWINPUTDEVICE devices, UINT count,
                                       UINT size) { return TRUE; }

static int testGetSystemMetrics(int index)
{
    switch (index)
    {
        case SM_XVIRTUALSCREEN: return desktopX;
        case SM_YVIRTUALSCREEN: return desktopY;
        case SM_CXSCREEN: case SM_CXVIRTUALSCREEN: return 1920;
        case SM_CYSCREEN: case SM_CYVIRTUALSCREEN: return 1080;
        default: return 0;
    }
}

static BOOL testScreenToClient(HWND handle, LPPOINT pos)
{
    pos->x -= 460;
    pos->y -= 160;
    return TRUE;
}

static BOOL testClientToScreen(HWND handle, LPPOINT pos)
{
    pos->x += 460;
    pos->y += 160;
    return TRUE;
}

static void cursorCallback(GLFWwindow* window, double x, double y)
{
    cursorEvents++;
}

static void beginCapture(double x, double y)
{
    memset(&testWindow, 0, sizeof(testWindow));
    memset(&packet, 0, sizeof(packet));
    packet.header.dwType = RIM_TYPEMOUSE;
    packet.header.hDevice = (HANDLE) 1;
    testWindow.rawMouseMotion = GLFW_TRUE;
    testWindow.cursorMode = GLFW_CURSOR_DISABLED;
    testWindow.virtualCursorPosX = x;
    testWindow.virtualCursorPosY = y;
    testWindow.callbacks.cursorPos = cursorCallback;
    _glfw.win32.disabledCursorWindow = &testWindow;
    _glfw.win32.rawInput = &rawBuffer;
    _glfw.win32.rawInputSize = sizeof(rawBuffer);
    cursorEvents = desktopX = desktopY = 0;
    enableRawMouseMotion(&testWindow);
    _glfwSetCursorPosWin32(&testWindow, 400, 250);
}

static void dispatch(USHORT flags, LONG x, LONG y)
{
    packet.data.mouse.usFlags = flags;
    packet.data.mouse.lLastX = x;
    packet.data.mouse.lLastY = y;
    windowProc(NULL, WM_INPUT, 0, 0);
}

static void absolute(USHORT flags, int x, int y)
{
    const int originX = (flags & MOUSE_VIRTUAL_DESKTOP) ? desktopX : 0;
    const int originY = (flags & MOUSE_VIRTUAL_DESKTOP) ? desktopY : 0;
    dispatch(flags, (LONG) ((x + 460 - originX + 0.5) * 65535 / 1920),
                    (LONG) ((y + 160 - originY + 0.5) * 65535 / 1080));
}

static void check(int condition, const char* name)
{
    printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    if (!condition)
        failures++;
}

static int at(double x, double y)
{
    return testWindow.virtualCursorPosX == x &&
           testWindow.virtualCursorPosY == y;
}

int main(void)
{
    // These exact packets were recorded from UU remote input after capture.
    beginCapture(448, 294);
    dispatch(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 31009, 27575);
    check(at(448, 294) && cursorEvents == 0, "UU first capture has no (+48,+44) jump");
    dispatch(MOUSE_MOVE_RELATIVE, -2, 1);
    check(at(446, 295), "relative movement immediately after capture is preserved");

    beginCapture(322, 104);
    dispatch(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 26706, 16035);
    check(at(322, 104) && cursorEvents == 0, "UU second capture has no (-78,-146) jump");
    _glfwSetCursorPosWin32(&testWindow, 400, 250);
    dispatch(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 26706, 16035);
    check(at(322, 104) && cursorEvents == 0, "stationary absolute sample after recenter is ignored");
    _glfwSetCursorPosWin32(&testWindow, 400, 250);
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 332, 100);
    check(at(332, 100), "real absolute movement survives recentering");

    packet.data.mouse.usButtonFlags = RI_MOUSE_RIGHT_BUTTON_UP;
    dispatch(MOUSE_MOVE_RELATIVE, 0, 0);
    packet.data.mouse.usButtonFlags = 0;
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 335, 102);
    check(at(335, 102), "button-only packets do not discard the next movement");
    dispatch(MOUSE_MOVE_RELATIVE, 4, -2);
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 100, 100);
    check(at(339, 100), "relative-to-absolute transition rebases");
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 105, 106);
    check(at(344, 106), "absolute movement resumes after mode switch");

    packet.header.hDevice = (HANDLE) 2;
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 200, 200);
    check(at(344, 106), "new absolute device establishes its own baseline");
    enableRawMouseMotion(&testWindow);
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, 600, 300);
    check(at(344, 106), "re-enabling raw input resets the baseline");

    beginCapture(12, 34);
    dispatch(MOUSE_MOVE_RELATIVE, 5, -7);
    check(at(17, 27), "first relative movement is never skipped");
    testWindow.rawMouseMotion = GLFW_FALSE;
    dispatch(MOUSE_MOVE_RELATIVE, 50, 50);
    check(at(17, 27), "raw input is ignored when disabled");

    beginCapture(12, 34);
    desktopX = -1920;
    desktopY = -1080;
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, -1000, -500);
    _glfwSetCursorPosWin32(&testWindow, 400, 250);
    absolute(MOUSE_MOVE_ABSOLUTE | MOUSE_VIRTUAL_DESKTOP, -991, -504);
    check(at(21, 30), "negative virtual desktop origin preserves motion");
    absolute(MOUSE_MOVE_ABSOLUTE, 200, 200);
    check(at(21, 30), "desktop coordinate-space switch rebases");
    absolute(MOUSE_MOVE_ABSOLUTE, 203, 205);
    check(at(24, 35), "primary-monitor absolute motion remains functional");
    return failures ? 1 : 0;
}
