#pragma once
#include <juce_core/juce_core.h>
#include <atomic>
#include <memory>

using Packet = std::shared_ptr<const juce::MemoryBlock>;

class ListenerConnection;
class CloudflaredTunnel;

enum class TunnelState { idle, starting, verifying, online, unconfirmed, missingBinary, disabled, error, authError };

/**
 * Process-wide singleton (use via juce::SharedResourcePointer<StreamHub>).
 *
 * Embedded relay: a small HTTP server on 127.0.0.1 that serves the web player and the
 * /listen WebSocket, plus a managed `cloudflared` that makes it public:
 *  - no settings: quick tunnel on a random port -> https://<random words>.trycloudflare.com/
 *  - named tunnel configured (StreamSettings): fixed port 18765 ->
 *    https://<host>/<session code>/   (new code every session; old links stop working)
 *
 * Nothing is started until activate() is called (the plug-in does that only once real
 * audio flows), so DAW plug-in scans never spawn a tunnel.
 */
class StreamHub : private juce::Thread
{
public:
    StreamHub();
    ~StreamHub() override;

    /** Starts the HTTP server and tunnel. Thread-safe and idempotent. */
    void activate();

    /** Stops server + tunnel (e.g. after the link settings changed). The plug-in
        re-activates it automatically as soon as audio flows again. */
    void deactivate();

    /** True when a named tunnel (stable hostname) is configured and in use. */
    bool isNamedMode() const noexcept              { return namedMode.load(); }
    /** Last startup problem of the local server (e.g. port already in use). */
    juce::String getServerError() const            { const juce::ScopedLock sl (lock); return serverError; }
    bool isActive() const noexcept                 { return active.load(); }

    /** Only one plug-in instance streams at a time. */
    bool claimSource (const void* owner) noexcept;
    void releaseSource (const void* owner) noexcept;
    bool isSource (const void* owner) const noexcept { return source.load() == owner; }

    /** Called from the sender thread with a complete header+PCM packet. */
    void publish (const void* owner, Packet packet, juce::uint32 sampleRate, int bitDepth);

    int getListenerCount() const noexcept          { return listenerCount.load(); }
    int getPort() const noexcept                   { return port.load(); }
    juce::String getPublicUrl() const;
    TunnelState getTunnelState() const;
    bool isSourceLive() const noexcept;

private:
    void run() override;
    void handleConnection (std::unique_ptr<juce::StreamingSocket>);
    void sendHttp (juce::StreamingSocket&, const juce::String& status, const juce::String& contentType,
                   const void* body, size_t bodySize);
    juce::String statusJson() const;
    void broadcastStatus();

    const juce::String instanceToken;   // lets the link check recognise *this* instance
    juce::StreamingSocket server;
    juce::CriticalSection lock;                        // listeners, activation, sessionPrefix
    juce::CriticalSection tunnelLock;                  // the tunnel pointer
    juce::String sessionPrefix;                        // "" (quick tunnel) or "/<code>"
    juce::String serverError;
    std::atomic<bool> namedMode { false };
    juce::OwnedArray<ListenerConnection> listeners;
    std::unique_ptr<CloudflaredTunnel> tunnel;

    std::atomic<bool> active { false };
    std::atomic<const void*> source { nullptr };
    std::atomic<int> listenerCount { 0 }, port { 0 };
    std::atomic<juce::uint32> lastPacketMs { 0 }, fmtRate { 0 };
    std::atomic<int> fmtBits { 0 };

    JUCE_DECLARE_NON_COPYABLE (StreamHub)
};
