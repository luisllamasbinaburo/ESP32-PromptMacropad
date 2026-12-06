using MacropadBridge;

if (args.Contains("--help"))
{
    Console.WriteLine("MacropadBridge --broker HOST [--mqtt-port 1883] [--device Device1] [--batch 8] [--pause 10] [--dry-run]\n" +
        "  Types the prompts of the macropad where the cursor is.\n" +
        "  --batch N   characters sent together   --pause MS   pause between batches\n" +
        "  --dry-run   print the prompts instead of typing them\n" +
        "MQTT credentials: MACROPAD_MQTT_USER and MACROPAD_MQTT_PASSWORD. Broker: --broker or MACROPAD_BROKER.");
    return;
}

BridgeOptions options;
try { options = BridgeOptions.Parse(args); }
catch (ArgumentException e) { Console.Error.WriteLine(e.Message); Environment.ExitCode = 2; return; }

IKeyboard keyboard = options.DryRun || !OperatingSystem.IsWindows() ? new ConsoleKeyboard() : new WindowsKeyboard();
var typist = new Typist(keyboard, options);
var link = new MqttLink(options, new PromptGate(options), typist);

using var stop = new CancellationTokenSource();
Console.CancelKeyPress += (_, e) => { e.Cancel = true; stop.Cancel(); };
Console.WriteLine($"Prompt Macropad bridge · device {options.Device}{(options.DryRun ? " · DRY RUN" : "")} · Ctrl+C to stop");
await link.Run(stop.Token);
