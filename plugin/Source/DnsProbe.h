#pragma once
#include <juce_core/juce_core.h>

/**
 * "Does this hostname exist yet?" without poisoning anybody's DNS cache.
 *
 * A quick-tunnel hostname is printed by cloudflared a few seconds before its DNS
 * record exists. Asking a normal (recursive) resolver too early makes it cache
 * NXDOMAIN for minutes, so the link looks broken for everyone using that resolver.
 * We therefore ask the zone's *authoritative* name servers directly over UDP/53:
 * they don't cache, always answer from the source, and leave no trace elsewhere.
 */
namespace DnsProbe
{
    /** Minimal DNS query (A record, RD=0) for an authoritative server. */
    inline juce::MemoryBlock buildQuery (const juce::String& host, juce::uint16 id)
    {
        juce::MemoryOutputStream q;
        q.writeByte ((char) (id >> 8));  q.writeByte ((char) (id & 0xff));
        q.writeByte (0); q.writeByte (0);              // flags: standard query, no recursion
        q.writeByte (0); q.writeByte (1);              // QDCOUNT = 1
        for (int i = 0; i < 6; ++i) q.writeByte (0);   // AN, NS, AR = 0
        for (auto& label : juce::StringArray::fromTokens (host.trimCharactersAtEnd ("."), ".", {}))
        {
            const auto utf8 = label.toStdString();
            q.writeByte ((char) utf8.size());
            q.write (utf8.data(), utf8.size());
        }
        q.writeByte (0);
        q.writeByte (0); q.writeByte (1);              // QTYPE  = A
        q.writeByte (0); q.writeByte (1);              // QCLASS = IN
        return q.getMemoryBlock();
    }

    /** 1 = record exists, 0 = NXDOMAIN / no data yet, -1 = not a valid answer. */
    inline int parseResponse (const void* data, int size, juce::uint16 id)
    {
        if (size < 12) return -1;
        auto* p = static_cast<const juce::uint8*> (data);
        if (((p[0] << 8) | p[1]) != id) return -1;
        if ((p[2] & 0x80) == 0) return -1;             // not a response
        const int rcode = p[3] & 0x0f;
        const int ancount = (p[6] << 8) | p[7];
        if (rcode == 3) return 0;                      // NXDOMAIN
        if (rcode != 0) return -1;
        return ancount > 0 ? 1 : 0;
    }

    /** DNS-over-HTTPS JSON query to Cloudflare (only used for long-lived, existing
        names: the zone's NS records and their addresses — never for the new host). */
    inline juce::var dohJson (const juce::String& name, const juce::String& type)
    {
        const auto u = juce::URL ("https://cloudflare-dns.com/dns-query")
                           .withParameter ("name", name)
                           .withParameter ("type", type);
        int status = 0;
        auto stream = u.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                               .withExtraHeaders ("Accept: application/dns-json")
                                               .withConnectionTimeoutMs (4000)
                                               .withStatusCode (&status));
        if (stream == nullptr || status != 200) return {};
        return juce::JSON::parse (stream->readEntireStreamAsString());
    }

    /** IPv4 addresses of the authoritative servers of `zone` (cached after first success). */
    inline juce::StringArray authoritativeServers (const juce::String& zone)
    {
        static juce::CriticalSection cs;
        static juce::StringArray cached;
        {
            const juce::ScopedLock sl (cs);
            if (! cached.isEmpty()) return cached;
        }

        juce::StringArray ips;
        const auto ns = dohJson (zone, "NS").getProperty ("Answer", {});
        if (ns.isArray())
            for (auto& rec : *ns.getArray())
                if ((int) rec.getProperty ("type", 0) == 2)
                {
                    const auto nsName = rec.getProperty ("data", {}).toString().trimCharactersAtEnd (".");
                    const auto a = dohJson (nsName, "A").getProperty ("Answer", {});
                    if (a.isArray())
                        for (auto& arec : *a.getArray())
                            if ((int) arec.getProperty ("type", 0) == 1)
                                ips.addIfNotAlreadyThere (arec.getProperty ("data", {}).toString());
                }

        const juce::ScopedLock sl (cs);
        if (! ips.isEmpty()) cached = ips;
        return ips;
    }

    /** 1 = exists, 0 = not yet, -1 = can't tell (UDP/53 or DoH blocked). */
    inline int lookup (const juce::String& host, const juce::String& zone, juce::String& detail)
    {
        const auto servers = authoritativeServers (zone);
        if (servers.isEmpty()) { detail = "authoritative servers unknown (DoH blocked?)"; return -1; }

        const auto id = (juce::uint16) juce::Random::getSystemRandom().nextInt (65536);
        const auto query = buildQuery (host, id);

        for (int i = 0; i < juce::jmin (3, servers.size()); ++i)
        {
            juce::DatagramSocket sock (false);
            if (! sock.bindToPort (0)) continue;
            if (sock.write (servers[i], 53, query.getData(), (int) query.getSize()) <= 0) continue;
            if (sock.waitUntilReady (true, 2000) != 1) continue;

            juce::uint8 buf[1500];
            juce::String sender;
            int senderPort = 0;
            const int n = sock.read (buf, (int) sizeof (buf), false, sender, senderPort);
            const int r = parseResponse (buf, n, id);
            if (r >= 0)
            {
                detail = (r == 1 ? "exists" : "not yet") + juce::String (" (") + servers[i]
                       + ", rcode " + juce::String (buf[3] & 0x0f) + ", aa " + juce::String ((buf[2] >> 2) & 1)
                       + ", an " + juce::String ((buf[6] << 8) | buf[7])
                       + ", ns " + juce::String ((buf[8] << 8) | buf[9]) + ")";
                return r;
            }
        }
        detail = "no answer from authoritative DNS (UDP 53 blocked?)";
        return -1;
    }
}
