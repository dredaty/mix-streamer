#pragma once
#include <juce_data_structures/juce_data_structures.h>

/**
 * Per-computer settings (not stored in the DAW project):
 * the hostname and token of a Cloudflare named tunnel for a stable link.
 *
 *   Windows: %APPDATA%\Samov Streamer\Samov Streamer.settings
 *   macOS:   ~/Library/Application Support/Samov Streamer/Samov Streamer.settings
 */
namespace StreamSettings
{
    /** Fixed local port for named-tunnel mode; the tunnel's public hostname in
        Cloudflare must point to http://127.0.0.1:<this port> (IPv4 only, not "localhost"). */
    constexpr int namedTunnelPort = 18765;

    inline juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options o;
        o.applicationName     = "Samov Streamer";
        o.folderName          = "Samov Streamer";
        o.filenameSuffix      = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.storageFormat       = juce::PropertiesFile::storeAsXML;
        return o;
    }

    struct Tunnel { juce::String host, token; bool isSet() const { return host.isNotEmpty() && token.isNotEmpty(); } };

    inline Tunnel load()
    {
        juce::PropertiesFile f (options());
        return { f.getValue ("tunnelHost"), f.getValue ("tunnelToken") };
    }

    inline bool save (const Tunnel& t)
    {
        juce::PropertiesFile f (options());
        f.setValue ("tunnelHost", t.host);
        f.setValue ("tunnelToken", t.token);
        return f.save();
    }

    /** "https://Listen.Example.sk/" -> "listen.example.sk"; empty if it doesn't look like a hostname. */
    inline juce::String normaliseHost (juce::String h)
    {
        h = h.trim().fromLastOccurrenceOf ("://", false, false).upToFirstOccurrenceOf ("/", false, false).toLowerCase();
        if (! h.containsChar ('.') || ! h.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789.-")) return {};
        return h;
    }

    /** A Cloudflare tunnel token is base64 JSON {"a": account, "t": tunnel id, "s": secret}. */
    inline bool looksLikeTunnelToken (const juce::String& token)
    {
        juce::MemoryOutputStream decoded;
        if (! juce::Base64::convertFromBase64 (decoded, token.trim())) return false;
        const auto json = juce::JSON::parse (decoded.toString());
        return json.isObject() && json.hasProperty ("a") && json.hasProperty ("t") && json.hasProperty ("s");
    }

    /** Random code that makes every session's link unique, e.g. "k7x2m9qp". */
    inline juce::String newSessionCode()
    {
        const char* alphabet = "abcdefghjkmnpqrstuvwxyz23456789";   // no 0/o, 1/l/i
        auto& r = juce::Random::getSystemRandom();
        juce::String code;
        for (int i = 0; i < 8; ++i)
            code += juce::String::charToString ((juce::juce_wchar) alphabet[r.nextInt (31)]);
        return code;
    }
}
