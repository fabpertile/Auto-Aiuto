#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <string>

static std::string midiName(MIDIObjectRef object)
{
    CFStringRef name = nullptr;
    if (MIDIObjectGetStringProperty(object, kMIDIPropertyName, &name) != noErr || name == nullptr)
        return {};
    char buffer[256]{};
    const bool ok = CFStringGetCString(name, buffer, sizeof(buffer), kCFStringEncodingUTF8);
    CFRelease(name);
    return ok ? std::string(buffer) : std::string{};
}

static MIDIEndpointRef findIACBus1(bool verbose = true)
{
    const ItemCount total = MIDIGetNumberOfDestinations();
    if (verbose)
        std::printf("Available CoreMIDI destinations (%u):\n", (unsigned) total);
    MIDIEndpointRef match = 0;

    for (ItemCount i = 0; i < total; ++i)
    {
        const MIDIEndpointRef candidate = MIDIGetDestination(i);
        const std::string name = midiName(candidate);
        if (verbose)
            std::printf("  %u: %s\n", (unsigned) i + 1, name.empty() ? "(unnamed)" : name.c_str());

        // CoreMIDI commonly exposes an IAC port as "Bus 1", not "IAC Bus 1".
        if (name == "IAC Bus 1" || name == "Bus 1" ||
            (name.find("IAC") != std::string::npos && name.find("Bus 1") != std::string::npos))
            match = candidate;
    }

    if (verbose)
    {
        if (match != 0)
            std::printf("Selected IAC MIDI destination: %s\n", midiName(match).c_str());
        else
            std::printf("No matching IAC Bus 1 destination found. Check that the IAC Driver is online.\n");
    }

    return match;
}

int main()
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    bool reportedUdp = false;
    MIDIClientRef client = 0;
    MIDIPortRef output = 0;
    if (MIDIClientCreate(CFSTR("AUTO AIUTO MIDI Bridge"), nullptr, nullptr, &client) != noErr ||
        MIDIOutputPortCreate(client, CFSTR("AUTO AIUTO Output"), &output) != noErr)
    {
        std::fprintf(stderr, "Could not initialise CoreMIDI.\n");
        return 1;
    }

    const int socketFd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (socketFd < 0) {
        std::perror("socket");
        return 1;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(49321);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(socketFd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0) {
        std::perror("bind UDP 49321");
        return 1;
    }

    std::printf("AUTO AIUTO MIDI Bridge is running.\n");
    std::printf("Waiting for AUTO AIUTO on localhost UDP port 49321.\n");
    MIDIEndpointRef destination = findIACBus1();

    std::array<unsigned char, 12> packet{};
    std::array<int, 8> lastValues{};
    lastValues.fill(-1);
    // Rescan for IAC Bus 1 at most every 2 s while it is missing, and say so at most every 30 s,
    // so a missing IAC Driver cannot flood the log or burn CPU.
    auto lastScan = std::chrono::steady_clock::now();
    auto lastNotice = std::chrono::steady_clock::now();
    // MIDI send log lines are summarised at most once per second.
    auto lastSendLog = std::chrono::steady_clock::now() - std::chrono::seconds(5);
    int sendsSinceLog = 0;

    while (true)
    {
        const ssize_t count = recv(socketFd, packet.data(), packet.size(), 0);
        if (count == 12 && packet[0] == 'A' && packet[1] == 'A' && packet[2] == 'I')
        {
            if (!reportedUdp) {
                std::printf("Receiving AUTO AIUTO control data on UDP 49321.\n");
                reportedUdp = true;
            }
            if (packet[3] == '0') {
                lastValues.fill(-1);
                continue;
            }

            if (destination == 0)
            {
                const auto now = std::chrono::steady_clock::now();
                if (now - lastScan < std::chrono::seconds(2))
                    continue;
                lastScan = now;
                const bool announce = now - lastNotice > std::chrono::seconds(30);
                destination = findIACBus1(announce);
                if (destination == 0)
                {
                    if (announce)
                        lastNotice = now;
                    continue;
                }
                std::printf("Connected to IAC MIDI output. Sending eight faders.\n");
            }

            MIDIPacketList packetList;
            MIDIPacket* midiPacket = MIDIPacketListInit(&packetList);
            bool hasChanges = false;
            for (int channel = 0; channel < 8; ++channel)
            {
                const int value = packet[4 + channel] & 0x7F;
                if (value == lastValues[(size_t)channel])
                    continue;
                const Byte message[] = {
                    static_cast<Byte>(0xB0 | channel),
                    static_cast<Byte>(7),
                    static_cast<Byte>(value)
                };
                midiPacket = MIDIPacketListAdd(&packetList, sizeof(packetList), midiPacket, 0, sizeof(message), message);
                lastValues[(size_t)channel] = value;
                hasChanges = true;
            }
            if (hasChanges && midiPacket != nullptr) {
                const OSStatus sendStatus = MIDISend(output, destination, &packetList);
                ++sendsSinceLog;
                const auto now = std::chrono::steady_clock::now();
                if (sendStatus != noErr || now - lastSendLog >= std::chrono::seconds(1))
                {
                    std::printf("MIDI send: %s (status %d), %d update(s) since last line. CC7 on ch1-8: %d %d %d %d %d %d %d %d\n",
                                sendStatus == noErr ? "success" : "FAILED", (int) sendStatus, sendsSinceLog,
                                lastValues[0], lastValues[1], lastValues[2], lastValues[3],
                                lastValues[4], lastValues[5], lastValues[6], lastValues[7]);
                    lastSendLog = now;
                    sendsSinceLog = 0;
                }
            }
        }
        else if (count < 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }

    close(socketFd);
    return 0;
}
