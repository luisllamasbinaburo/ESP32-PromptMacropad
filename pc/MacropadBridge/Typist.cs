namespace MacropadBridge;

public enum AckResult { Typing, Typed, Rejected, Cancelled }

// The answer about the last prompt, published in every state message
public sealed record AckInfo(string Boot, uint Seq, AckResult Result, int Typed, int Total, string Reason);

public interface IKeyboard
{
    // The window that has the keyboard focus (0: none)
    nint ForegroundWindow();
    // Ctrl, Alt, Shift or Windows held on the real keyboard
    bool ModifiersDown();
    // Types the text as Unicode characters. False if the system refused the input.
    bool Type(string text);
}

// Types one prompt at a time into the window that had the focus when it arrived.
public sealed class Typist(IKeyboard keyboard, BridgeOptions options)
{
    // Wait this long for the user to release a modifier key before giving up
    public static readonly TimeSpan ModifierWait = TimeSpan.FromSeconds(3);

    readonly object sync = new();
    AckInfo? ack;
    bool typing;

    public event Action<AckInfo>? Changed;

    public (bool Typing, AckInfo? Ack) Snapshot()
    {
        lock (sync) return (typing, ack);
    }

    public void Reject(PromptRequest request, string reason) =>
        Set(new(request.Boot, request.Seq, AckResult.Rejected, 0, request.Text.Length, reason), false);

    // Starts typing, or rejects the prompt if another one is being typed. Returns the typing task.
    public Task Start(PromptRequest request, CancellationToken stop)
    {
        lock (sync)
        {
            if (typing)
            {
                ack = new(request.Boot, request.Seq, AckResult.Rejected, 0, request.Text.Length, "busy");
                Notify(ack);
                return Task.CompletedTask;
            }
            typing = true;
        }
        var target = keyboard.ForegroundWindow();
        if (target == 0)
        {
            Set(new(request.Boot, request.Seq, AckResult.Rejected, 0, request.Text.Length, "no window has the focus"), false);
            return Task.CompletedTask;
        }
        Set(new(request.Boot, request.Seq, AckResult.Typing, 0, request.Text.Length, ""), true);
        return Task.Run(() => Run(request, target, stop), CancellationToken.None);
    }

    async Task Run(PromptRequest request, nint target, CancellationToken stop)
    {
        string text = request.Text;
        int typed = 0;
        AckInfo Progress(AckResult result, string reason = "") => new(request.Boot, request.Seq, result, typed, text.Length, reason);
        try
        {
            while (typed < text.Length)
            {
                // Never type into another window: stop if the user moved the focus.
                if (keyboard.ForegroundWindow() != target) { Set(Progress(AckResult.Cancelled, "the focus moved to another window"), false); return; }
                // A held Ctrl or Alt would turn the characters into shortcuts.
                var waitUntil = DateTime.UtcNow + ModifierWait;
                while (keyboard.ModifiersDown())
                {
                    if (DateTime.UtcNow > waitUntil) { Set(Progress(AckResult.Cancelled, "a modifier key is held down"), false); return; }
                    await Task.Delay(20, stop);
                }
                int n = Math.Min(options.Batch, text.Length - typed);
                if (char.IsHighSurrogate(text[typed + n - 1]) && typed + n < text.Length) n++;   // keep surrogate pairs together
                if (!keyboard.Type(text.Substring(typed, n))) { Set(Progress(AckResult.Cancelled, "the system refused the input"), false); return; }
                typed += n;
                Set(Progress(typed < text.Length ? AckResult.Typing : AckResult.Typed), typed < text.Length);
                if (typed < text.Length && options.PauseMs > 0) await Task.Delay(options.PauseMs, stop);
            }
        }
        catch (OperationCanceledException)
        {
            Set(Progress(AckResult.Cancelled, "the bridge is stopping"), false);
        }
    }

    void Set(AckInfo info, bool stillTyping)
    {
        lock (sync) { ack = info; typing = stillTyping; }
        Notify(info);
    }

    void Notify(AckInfo info) => Changed?.Invoke(info);
}
