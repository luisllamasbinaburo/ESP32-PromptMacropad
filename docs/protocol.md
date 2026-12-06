# MQTT protocol v1

One macropad and one PC bridge share a `device` ID, `Device1` by default. Both messages are JSON, QoS 0 and never retained.

## Macropad → PC · `PromptMacropad/Device1/prompt`

One message per press.

```json
{
  "v": 1,
  "device": "Device1",
  "boot": "3f9a01c2",
  "seq": 4,
  "label": "Review diff",
  "text": "Review this diff. Look for bugs, regressions and edge cases. ..."
}
```

- `boot`: 8 lowercase hex characters, random on every power-up.
- `seq`: starts at 1 on every boot and grows with every press.
- `text`: 1..2048 bytes of UTF-8 with no control characters. The prompts live in the firmware (`Prompts.h`); the bridge has no list of its own.

The bridge types a prompt only if:

- the topic, `v` and `device` match and the message is not retained (a retained prompt on the broker would be typed again every time the bridge starts);
- `seq` is greater than the last one seen for that `boot`, so a repeated message is never typed twice;
- the text has no line breaks or other control characters (they could press Enter, or trigger shortcuts) and is not longer than 2048 bytes;
- nothing else is being typed and some window has the keyboard focus.

Malformed, foreign, retained and repeated messages are ignored without an answer. A new prompt that fails the last two rules is answered with `rejected`.

## PC → Macropad · `PromptMacropad/Device1/state`

Every 250 ms, and right away when the answer about a prompt changes.

```json
{
  "v": 1,
  "online": true,
  "device": "Device1",
  "state": "typing",
  "ack": { "boot": "3f9a01c2", "seq": 4, "result": "typing", "typed": 40, "total": 152 }
}
```

- `state`: `ready` or `typing`. The macropad does not send while the bridge is typing.
- `ack`: the last prompt the bridge answered, or `null`. `result` is `typing`, `typed`, `rejected` or `cancelled`. `typed` and `total` count UTF-16 characters, for the progress bar.
- The macropad only takes an `ack` whose `boot` and `seq` are those of the prompt it is waiting for. If none arrives within 3 s it shows **No answer** and never resends on its own.

The bridge's last will and its normal exit publish `{"v":1,"online":false}`. Even without it, 2.5 s without a state message and the macropad shows **No PC**. A prompt being typed is then forgotten: when the bridge comes back, nothing is typed again.

## Typing

The bridge types with `SendInput` and `KEYEVENTF_UNICODE`, in batches of 8 characters with a 10 ms pause (`--batch`, `--pause`). Each character is sent as Unicode, not as a key, so the keyboard layout of the PC does not matter.

- The target is the window that has the focus when the prompt arrives. If the focus moves to another window, typing stops: `cancelled`.
- While Ctrl, Alt, Shift or Windows is held on the real keyboard, typing waits (they would turn characters into shortcuts). After 3 s it gives up: `cancelled`.
- What was already typed stays in the window.
