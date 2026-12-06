// Checks of the PC bridge without a broker or a real keyboard: message validation,
// typing (with a fake keyboard) and the state message the firmware reads.
using System.Text;
using System.Text.Json;
using MacropadBridge;

var options = new BridgeOptions("localhost", 1883, "Device1", 4, 0, true, null, null);
int checks = 0;

void Check(bool condition, string what)
{
    checks++;
    if (!condition) { Console.Error.WriteLine($"FAILED: {what}"); Environment.Exit(1); }
}

byte[] Message(string boot = "0a1b2c3d", uint seq = 1, string text = "Review this diff.", string device = "Device1", int v = 1) =>
    JsonSerializer.SerializeToUtf8Bytes(new { v, device, boot, seq, label = "Review diff", text });

// ---------------------------------------------------------------- PromptGate
{
    var gate = new PromptGate(options);
    var ok = gate.Check(options.PromptTopic, false, Message());
    Check(ok.Verdict == Verdict.Accept && ok.Request!.Text == "Review this diff." && ok.Request.Label == "Review diff", "a valid prompt is accepted");
    Check(gate.Check(options.PromptTopic, false, Message()).Verdict == Verdict.Ignore, "the same seq is not typed twice");
    Check(gate.Check(options.PromptTopic, false, Message(seq: 0)).Verdict == Verdict.Ignore, "seq 0 is ignored");
    Check(gate.Check(options.PromptTopic, false, Message(seq: 2)).Verdict == Verdict.Accept, "the next seq is accepted");
    Check(gate.Check(options.PromptTopic, false, Message(boot: "99999999", seq: 1)).Verdict == Verdict.Accept, "a new boot starts again at seq 1");
    Check(gate.Check(options.PromptTopic, false, Message(boot: "99999999", seq: 1)).Verdict == Verdict.Ignore, "and repeats are still dropped");

    var fresh = new PromptGate(options);
    Check(fresh.Check(options.PromptTopic, true, Message()).Verdict == Verdict.Ignore, "retained messages are ignored");
    Check(fresh.Check("PromptMacropad/Device2/prompt", false, Message()).Verdict == Verdict.Ignore, "other topics are ignored");
    Check(fresh.Check(options.PromptTopic, false, Message(device: "Device2")).Verdict == Verdict.Ignore, "other devices are ignored");
    Check(fresh.Check(options.PromptTopic, false, Message(v: 2)).Verdict == Verdict.Ignore, "other versions are ignored");
    Check(fresh.Check(options.PromptTopic, false, Message(boot: "XYZ")).Verdict == Verdict.Ignore, "bad boot ids are ignored");
    Check(fresh.Check(options.PromptTopic, false, Encoding.UTF8.GetBytes("{not json")).Verdict == Verdict.Ignore, "malformed JSON is ignored");
    Check(fresh.Check(options.PromptTopic, false, Encoding.UTF8.GetBytes("[1,2]")).Verdict == Verdict.Ignore, "non-objects are ignored");
    Check(fresh.Check(options.PromptTopic, false, new byte[PromptGate.MaxPayloadBytes + 1]).Verdict == Verdict.Ignore, "huge payloads are ignored");

    uint seq = 10;
    GateResult Text(string text) => fresh.Check(options.PromptTopic, false, Message(seq: seq++, text: text));
    Check(Text("two\nlines").Verdict == Verdict.Reject, "line breaks are rejected (they would press Enter)");
    Check(Text("tab\there").Verdict == Verdict.Reject, "tabs are rejected");
    Check(Text("sep" + (char)0x2028 + "arator").Verdict == Verdict.Reject, "Unicode line separators are rejected");
    Check(Text("").Verdict == Verdict.Reject, "empty text is rejected");
    Check(Text(new string('a', PromptGate.MaxTextBytes + 1)).Verdict == Verdict.Reject, "too long text is rejected");
    Check(Text(new string('a', PromptGate.MaxTextBytes)).Verdict == Verdict.Accept, "the longest text is accepted");
    Check(Text("Revisión del código: ñ, €, 😀").Verdict == Verdict.Accept, "accents and emoji are accepted");
    Check(PromptGate.Printable("Re\u0001view ñ diff", 48) == "Review  diff", "console labels are printable ASCII");
}

// ---------------------------------------------------------------- Typist
var request = new PromptRequest("0a1b2c3d", 1, "Review diff", "Revisión 😀 done");
{
    var keyboard = new FakeKeyboard();
    var typist = new Typist(keyboard, options);
    var seen = new List<AckInfo>();
    typist.Changed += seen.Add;
    await typist.Start(request, CancellationToken.None);
    Check(keyboard.Text.ToString() == request.Text, "the whole text is typed");
    Check(keyboard.Batches.All(b => !char.IsHighSurrogate(b[^1])), "surrogate pairs are never split between batches");
    var (typing, ack) = typist.Snapshot();
    Check(!typing && ack!.Result == AckResult.Typed && ack.Typed == request.Text.Length && ack.Total == request.Text.Length, "the ack says typed");
    Check(seen.First().Result == AckResult.Typing && seen.Count(a => a.Result == AckResult.Typing) >= 2, "progress is reported while typing");
}
{
    var keyboard = new FakeKeyboard { Window = 0 };
    var typist = new Typist(keyboard, options);
    await typist.Start(request, CancellationToken.None);
    Check(typist.Snapshot().Ack!.Result == AckResult.Rejected && keyboard.Text.Length == 0, "nothing is typed without a focused window");
}
{
    var keyboard = new FakeKeyboard { MoveFocusAfter = 2 };
    var typist = new Typist(keyboard, options);
    await typist.Start(request, CancellationToken.None);
    var ack = typist.Snapshot().Ack!;
    Check(ack.Result == AckResult.Cancelled && ack.Typed == keyboard.Text.Length && ack.Typed < request.Text.Length,
        "typing stops when the focus moves to another window");
}
{
    var keyboard = new FakeKeyboard { Refuse = true };
    var typist = new Typist(keyboard, options);
    await typist.Start(request, CancellationToken.None);
    Check(typist.Snapshot().Ack!.Result == AckResult.Cancelled, "a refused SendInput cancels");
}
{
    var keyboard = new FakeKeyboard { ModifierChecks = 3 };
    var typist = new Typist(keyboard, options);
    await typist.Start(request, CancellationToken.None);
    Check(typist.Snapshot().Ack!.Result == AckResult.Typed && keyboard.Text.ToString() == request.Text, "typing waits for a held modifier to be released");
}
{
    var keyboard = new FakeKeyboard { Gate = new SemaphoreSlim(0) };
    var typist = new Typist(keyboard, options with { PauseMs = 1 });
    var first = typist.Start(request, CancellationToken.None);
    await typist.Start(request with { Seq = 2 }, CancellationToken.None);
    var ack = typist.Snapshot().Ack!;
    Check(ack.Seq == 2 && ack.Result == AckResult.Rejected && ack.Reason == "busy", "a second prompt while typing is rejected as busy");
    keyboard.Gate.Release(100);
    await first;
    Check(typist.Snapshot().Ack!.Result == AckResult.Typed && keyboard.Text.ToString() == request.Text, "the first one still finishes");
}

// ---------------------------------------------------------------- state message
{
    using var doc = JsonDocument.Parse(MqttLink.StatePayload(options, true,
        new AckInfo("0a1b2c3d", 7, AckResult.Typing, 3, 40, "")));
    var p = doc.RootElement;
    Check(p.GetProperty("v").GetInt32() == 1 && p.GetProperty("online").GetBoolean() && p.GetProperty("device").GetString() == "Device1", "state header");
    Check(p.GetProperty("state").GetString() == "typing", "state typing");
    var a = p.GetProperty("ack");
    Check(a.GetProperty("boot").GetString() == "0a1b2c3d" && a.GetProperty("seq").GetUInt32() == 7 &&
          a.GetProperty("result").GetString() == "typing" && a.GetProperty("typed").GetInt32() == 3 && a.GetProperty("total").GetInt32() == 40, "ack fields");
    Check(Encoding.UTF8.GetByteCount(MqttLink.StatePayload(options, false, new AckInfo("0a1b2c3d", uint.MaxValue, AckResult.Cancelled, 2048, 2048, "x"))) <= 512,
        "the longest state fits the firmware limit (512 bytes)");
    using var idle = JsonDocument.Parse(MqttLink.StatePayload(options, false, null));
    Check(idle.RootElement.GetProperty("state").GetString() == "ready" && idle.RootElement.GetProperty("ack").ValueKind == JsonValueKind.Null, "idle state has no ack");
}

// ---------------------------------------------------------------- options
Check(BridgeOptions.Parse(["--broker", "10.0.0.2", "--dry-run"]).PromptTopic == "PromptMacropad/Device1/prompt", "default topics");
Check(Throws(() => BridgeOptions.Parse(["--broker", "h", "--device", "a/b", "--dry-run"])), "device names cannot contain '/'");
Check(Throws(() => BridgeOptions.Parse(["--broker", "h", "--batch", "0", "--dry-run"])), "batch out of range");
Check(Throws(() => BridgeOptions.Parse(["--bogus"])), "unknown options");

Console.WriteLine($"All {checks} bridge checks passed");

static bool Throws(Action action)
{
    try { action(); return false; } catch (ArgumentException) { return true; }
}

sealed class FakeKeyboard : IKeyboard
{
    public nint Window = 42;
    public int MoveFocusAfter = -1;    // batches before the focus moves away
    public int ModifierChecks;         // how many checks report a held modifier
    public bool Refuse;
    public SemaphoreSlim? Gate;        // blocks each batch until released
    public readonly StringBuilder Text = new();
    public readonly List<string> Batches = [];

    public nint ForegroundWindow() => MoveFocusAfter >= 0 && Batches.Count >= MoveFocusAfter ? 99 : Window;
    public bool ModifiersDown() => ModifierChecks-- > 0;
    public bool Type(string text)
    {
        Gate?.Wait();
        if (Refuse) return false;
        Batches.Add(text);
        Text.Append(text);
        return true;
    }
}
