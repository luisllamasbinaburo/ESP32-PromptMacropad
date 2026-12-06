using System.Text;
using System.Text.Json;

namespace MacropadBridge;

public sealed record PromptRequest(string Boot, uint Seq, string Label, string Text);

public enum Verdict
{
    Ignore,   // not for us, malformed, retained or a repeat: no answer at all
    Reject,   // a new prompt from our device that cannot be typed: answer "rejected"
    Accept
}

public sealed record GateResult(Verdict Verdict, PromptRequest? Request, string Reason);

// Checks every MQTT message before anything is typed. Kept apart from the network code
// so the tests exercise exactly the production path.
public sealed class PromptGate(BridgeOptions options)
{
    public const int MaxPayloadBytes = 8192;
    public const int MaxTextBytes = 2048;   // the same limit as the firmware

    string? lastBoot;
    uint lastSeq;

    public GateResult Check(string topic, bool retained, ReadOnlySpan<byte> payload)
    {
        if (topic != options.PromptTopic) return Ignore("other topic");
        // A retained prompt would be typed again every time the bridge starts.
        if (retained) return Ignore("retained message");
        if (payload.Length > MaxPayloadBytes) return Ignore("too large");

        string boot, label, text;
        uint seq;
        try
        {
            var reader = new Utf8JsonReader(payload);
            using var doc = JsonDocument.ParseValue(ref reader);
            var p = doc.RootElement;
            if (p.ValueKind != JsonValueKind.Object || p.GetProperty("v").GetInt32() != 1) return Ignore("bad version");
            if (p.GetProperty("device").GetString() != options.Device) return Ignore("other device");
            boot = p.GetProperty("boot").GetString() ?? "";
            seq = p.GetProperty("seq").GetUInt32();
            label = p.TryGetProperty("label", out var l) && l.ValueKind == JsonValueKind.String ? l.GetString()! : "";
            text = p.GetProperty("text").GetString() ?? "";
        }
        catch (Exception e) when (e is JsonException or KeyNotFoundException or InvalidOperationException or FormatException)
        {
            return Ignore("malformed");
        }

        if (boot.Length != 8 || !boot.All(char.IsAsciiHexDigitLower) || seq == 0) return Ignore("bad id");
        // Each press is typed once: a repeated or older seq of the same boot is dropped.
        if (boot == lastBoot && seq <= lastSeq) return Ignore("repeat");
        lastBoot = boot;
        lastSeq = seq;

        var request = new PromptRequest(boot, seq, Printable(label, 48), text);
        string? problem = TextProblem(text);
        return problem is null ? new(Verdict.Accept, request, "") : new(Verdict.Reject, request, problem);
    }

    // Why a text cannot be typed, or null. Line breaks and other control characters are refused:
    // they could press Enter and send the prompt, or trigger shortcuts.
    public static string? TextProblem(string text)
    {
        if (text.Length == 0) return "empty text";
        if (Encoding.UTF8.GetByteCount(text) > MaxTextBytes) return $"longer than {MaxTextBytes} bytes";
        for (int i = 0; i < text.Length; i++)
        {
            char c = text[i];
            if (char.IsControl(c) || c == (char)0x2028 || c == (char)0x2029) return "control character or line break";
            if (char.IsHighSurrogate(c) && (i + 1 == text.Length || !char.IsLowSurrogate(text[++i]))) return "broken UTF-16";
            if (char.IsLowSurrogate(c)) return "broken UTF-16";
        }
        return null;
    }

    // For the console: printable ASCII only, shortened
    public static string Printable(string text, int max)
    {
        var s = new string(text.Where(c => c >= ' ' && c < '\u007f').ToArray()).Trim();
        return s.Length <= max ? s : s[..max];
    }

    static GateResult Ignore(string reason) => new(Verdict.Ignore, null, reason);
}
