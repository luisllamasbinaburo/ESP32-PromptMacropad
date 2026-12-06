using System.Runtime.InteropServices;
using System.Runtime.Versioning;

namespace MacropadBridge;

// Types through SendInput with KEYEVENTF_UNICODE: each UTF-16 unit is sent as a character,
// not as a key, so the keyboard layout does not matter and accents or emoji work.
[SupportedOSPlatform("windows")]
public sealed class WindowsKeyboard : IKeyboard
{
    const uint INPUT_KEYBOARD = 1;
    const uint KEYEVENTF_KEYUP = 0x0002, KEYEVENTF_UNICODE = 0x0004;
    const int VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12, VK_LWIN = 0x5B, VK_RWIN = 0x5C;

    [StructLayout(LayoutKind.Sequential)]
    struct KEYBDINPUT { public ushort wVk, wScan; public uint dwFlags, time; public nint dwExtraInfo; }

    // INPUT is a union; MOUSEINPUT is its largest member, so pad to its size.
    [StructLayout(LayoutKind.Explicit)]
    struct InputUnion { [FieldOffset(0)] public KEYBDINPUT ki; [FieldOffset(0)] public MouseInputPad pad; }

    [StructLayout(LayoutKind.Sequential)]
    struct MouseInputPad { public int dx, dy; public uint mouseData, dwFlags, time; public nint dwExtraInfo; }

    [StructLayout(LayoutKind.Sequential)]
    struct INPUT { public uint type; public InputUnion u; }

    [DllImport("user32.dll", SetLastError = true)]
    static extern uint SendInput(uint nInputs, INPUT[] pInputs, int cbSize);

    [DllImport("user32.dll")]
    static extern nint GetForegroundWindow();

    [DllImport("user32.dll")]
    static extern short GetAsyncKeyState(int vKey);

    public nint ForegroundWindow() => GetForegroundWindow();

    public bool ModifiersDown() =>
        new[] { VK_SHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN }.Any(vk => (GetAsyncKeyState(vk) & 0x8000) != 0);

    public bool Type(string text)
    {
        var inputs = new INPUT[text.Length * 2];
        for (int i = 0; i < text.Length; i++)
        {
            inputs[2 * i] = Key(text[i], KEYEVENTF_UNICODE);
            inputs[2 * i + 1] = Key(text[i], KEYEVENTF_UNICODE | KEYEVENTF_KEYUP);
        }
        return SendInput((uint)inputs.Length, inputs, Marshal.SizeOf<INPUT>()) == inputs.Length;
    }

    static INPUT Key(char c, uint flags) =>
        new() { type = INPUT_KEYBOARD, u = new() { ki = new() { wScan = c, dwFlags = flags } } };
}

// --dry-run: prints what would be typed. The "window" never changes.
public sealed class ConsoleKeyboard : IKeyboard
{
    public nint ForegroundWindow() => 1;
    public bool ModifiersDown() => false;
    public bool Type(string text) { Console.Write(text); return true; }
}
