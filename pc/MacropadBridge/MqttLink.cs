using System.Text.Json;
using MQTTnet;
using MQTTnet.Client;

namespace MacropadBridge;

// Receives prompts from the macropad and publishes the bridge state every 250 ms
// (and right away when the answer about a prompt changes).
public sealed class MqttLink(BridgeOptions options, PromptGate gate, Typist typist)
{
    public const string OfflinePayload = "{\"v\":1,\"online\":false}";
    static readonly TimeSpan Heartbeat = TimeSpan.FromMilliseconds(250);

    readonly SemaphoreSlim changed = new(0);

    // The state message. Kept apart so the tests check exactly what is published.
    public static string StatePayload(BridgeOptions options, bool typing, AckInfo? ack) => JsonSerializer.Serialize(new
    {
        v = 1,
        online = true,
        device = options.Device,
        state = typing ? "typing" : "ready",
        ack = ack is null ? null : new
        {
            boot = ack.Boot,
            seq = ack.Seq,
            result = ack.Result.ToString().ToLowerInvariant(),
            typed = ack.Typed,
            total = ack.Total
        }
    });

    // Handles one incoming message: check it, then type it or answer why not.
    public Task Handle(string topic, bool retained, ReadOnlySpan<byte> payload, CancellationToken stop)
    {
        var result = gate.Check(topic, retained, payload);
        switch (result.Verdict)
        {
            case Verdict.Accept:
                Console.WriteLine($"{DateTime.Now:HH:mm:ss} Typing \"{result.Request!.Label}\" ({result.Request.Text.Length} characters)");
                return typist.Start(result.Request, stop);
            case Verdict.Reject:
                Console.WriteLine($"{DateTime.Now:HH:mm:ss} Rejected \"{result.Request!.Label}\": {result.Reason}");
                typist.Reject(result.Request, result.Reason);
                break;
            default:
                if (topic == options.PromptTopic) Console.WriteLine($"{DateTime.Now:HH:mm:ss} Ignored a message: {result.Reason}");
                break;
        }
        return Task.CompletedTask;
    }

    public async Task Run(CancellationToken stop)
    {
        typist.Changed += info =>
        {
            // In a dry run the prompt was printed without a line break: start a new line.
            string newLine = options.DryRun ? Environment.NewLine : "";
            if (info.Result == AckResult.Typed)
                Console.WriteLine($"{newLine}{DateTime.Now:HH:mm:ss} Done");
            else if (info.Result is AckResult.Cancelled or AckResult.Rejected && info.Reason != "")
                Console.WriteLine($"{newLine}{DateTime.Now:HH:mm:ss} {info.Result}: {info.Reason}");
            if (changed.CurrentCount == 0) changed.Release();
        };

        using var client = new MqttFactory().CreateMqttClient();
        client.ApplicationMessageReceivedAsync += e =>
        {
            var m = e.ApplicationMessage;
            _ = Handle(m.Topic, m.Retain, m.PayloadSegment.AsSpan(), stop);
            return Task.CompletedTask;
        };
        var builder = new MqttClientOptionsBuilder().WithTcpServer(options.Broker, options.MqttPort)
            .WithClientId($"macropad-pc-{options.Device}-{Guid.NewGuid():N}")
            .WithCleanSession().WithTimeout(TimeSpan.FromSeconds(3))
            .WithWillTopic(options.StateTopic).WithWillPayload(OfflinePayload).WithWillRetain(false);
        if (!string.IsNullOrEmpty(options.User)) builder.WithCredentials(options.User, options.Password);

        bool wasConnected = false;
        try
        {
            while (!stop.IsCancellationRequested)
            {
                try
                {
                    if (!client.IsConnected)
                    {
                        await client.ConnectAsync(builder.Build(), stop);
                        await client.SubscribeAsync(new MqttClientSubscribeOptionsBuilder()
                            .WithTopicFilter(options.PromptTopic).Build(), stop);
                        Console.WriteLine($"Connected to {options.Broker}:{options.MqttPort}, waiting for prompts on {options.PromptTopic}");
                        wasConnected = true;
                    }
                    var (typing, ack) = typist.Snapshot();
                    await client.PublishAsync(new MqttApplicationMessageBuilder().WithTopic(options.StateTopic)
                        .WithPayload(StatePayload(options, typing, ack)).WithRetainFlag(false).Build(), stop);
                    await changed.WaitAsync(Heartbeat, stop);
                }
                catch (OperationCanceledException) when (stop.IsCancellationRequested) { break; }
                catch (Exception e)
                {
                    if (wasConnected) Console.WriteLine($"MQTT disconnected: {e.Message}");
                    else Console.WriteLine($"Cannot connect to {options.Broker}:{options.MqttPort}: {e.Message}");
                    wasConnected = false;
                    if (client.IsConnected) try { await client.DisconnectAsync(cancellationToken: stop); } catch { }
                    await Task.Delay(2000, stop);
                }
            }
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested) { }
        finally
        {
            if (client.IsConnected)
            {
                using var timeout = new CancellationTokenSource(1500);
                try
                {
                    await client.PublishAsync(new MqttApplicationMessageBuilder().WithTopic(options.StateTopic)
                        .WithPayload(OfflinePayload).WithRetainFlag(false).Build(), timeout.Token);
                    await client.DisconnectAsync(cancellationToken: timeout.Token);
                }
                catch { }
            }
        }
    }
}
