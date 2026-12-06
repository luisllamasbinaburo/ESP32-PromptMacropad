namespace MacropadBridge;

public sealed record BridgeOptions(string Broker, int MqttPort, string Device, int Batch, int PauseMs,
    bool DryRun, string? User, string? Password)
{
    public string PromptTopic => $"PromptMacropad/{Device}/prompt";
    public string StateTopic => $"PromptMacropad/{Device}/state";

    public static BridgeOptions Parse(string[] args)
    {
        bool dryRun = false;
        var values = new Dictionary<string, string>();
        string[] names = ["--broker", "--mqtt-port", "--device", "--batch", "--pause"];
        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "--dry-run") { dryRun = true; continue; }
            if (!names.Contains(args[i]) || i + 1 == args.Length || values.ContainsKey(args[i]))
                throw new ArgumentException($"Invalid option: {args[i]}");
            values.Add(args[i], args[++i]);
        }
        string Value(string key, string fallback) => values.GetValueOrDefault(key, fallback);
        int Number(string key, int fallback, int min, int max) =>
            int.TryParse(Value(key, fallback.ToString()), out int n) && n >= min && n <= max
                ? n : throw new ArgumentException($"{key}: a value between {min} and {max}.");

        string device = Value("--device", "Device1");
        if (device.Length is < 1 or > 32 || device.Any(c => !char.IsAsciiLetterOrDigit(c) && c is not '-' and not '_'))
            throw new ArgumentException("--device: 1-32 ASCII letters, digits, '-' or '_'.");
        string? broker = values.GetValueOrDefault("--broker") ?? Environment.GetEnvironmentVariable("MACROPAD_BROKER");
        if (string.IsNullOrWhiteSpace(broker)) throw new ArgumentException("Pass --broker HOST (or set MACROPAD_BROKER).");
        if (!dryRun && !OperatingSystem.IsWindows())
            throw new ArgumentException("Typing is only implemented on Windows. Use --dry-run to print the prompts instead.");

        return new(broker, Number("--mqtt-port", 1883, 1, 65535), device,
            Number("--batch", 8, 1, 64), Number("--pause", 10, 0, 1000), dryRun,
            Environment.GetEnvironmentVariable("MACROPAD_MQTT_USER"),
            Environment.GetEnvironmentVariable("MACROPAD_MQTT_PASSWORD"));
    }
}
