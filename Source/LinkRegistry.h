#pragma once
#include <JuceHeader.h>
#include <map>

// =====================================================================
// ReviTape instance linking (SPEC section 5.1, added 2026-12-08 by
// user decision). Process-local shared registry: one instance of
// this struct per process, shared by every ReviTape instance in the
// same plugin binary via juce::SharedResourcePointer. Deliberately
// NOT shared across plugin types, DAW processes or projects in
// other processes (accepted v1.0 limitation): no file IO, no
// network, no IPC - the struct lives in process memory only.
//
// Each group (1=A, 2=B, 3=C) holds the last published parameter
// values, a monotonically increasing version and the origin
// instance ID. An instance publishes when its own synced parameters
// change, and applies a group's values when it sees a newer version
// whose origin is another instance. Origin + version together
// prevent feedback loops: an applying instance records the applied
// values as its own known state, so it does not re-publish them.
//
// v1.1.0 (SPEC section 5.2a): each group also carries the last A/B
// comparison EVENT (slot switch / A->B copy) with its OWN version
// counter and origin ID, separate from the parameter version above.
// Snapshots are not parameters, so a slot switch cannot ride on the
// parameter sync; instead the GESTURE is published and each receiver
// performs it on its OWN snapshots. Applying a linked A/B event
// never re-publishes it (the receiver calls the local, non-publishing
// slot functions and marks the resulting parameter values as known,
// exactly like the parameter apply path).
// =====================================================================
namespace keisoplug
{

struct LinkSharedState
{
    struct GroupState
    {
        std::map<juce::String, float> values; // parameter ID -> plain value
        juce::uint64 version = 0;
        int originId = 0;
        bool hasValues = false;
    };

    struct ABEventState
    {
        int type = 0; // 1 = switch active slot, 2 = copy A to B
        int slot = 0; // target slot for type 1
        juce::uint64 version = 0;
        int originId = 0;
        bool hasEvent = false;
    };

    GroupState groups[4]; // index 0 unused (Off), 1=A, 2=B, 3=C
    ABEventState abEvents[4]; // same indexing as groups
    juce::CriticalSection lock;
};

// =====================================================================
// Deck crosstalk registry (SPEC 5.4b, v1.2.0). Same process-local
// pattern as the link registry above: one struct per process,
// shared by every ReviTape instance in the same plugin binary.
// Per (deck, track) slot: the owning instance's ID and a rolling
// circular copy of its post-tape-stage stereo signal (the signal
// that is "on the tape": post saturation/EQ/wow/hiss, pre
// Mix/Output, pre NR decode), plus the total number of samples
// written so a receiver can pick up the most recent block.
// Claiming a slot: the later registration wins (the previous
// owner sees a foreign owner ID and stops writing). Exchange is
// block-based: a receiver reads the sender's most recent samples,
// so the bleed is delayed by up to one audio block.
// =====================================================================
struct DeckSharedState
{
    struct Slot
    {
        std::atomic<int> ownerId { 0 };
        std::atomic<juce::uint64> totalWritten { 0 };
        static constexpr int bufferSize = 8192;
        float data[2][bufferSize] = {};
    };

    Slot slots[5][25]; // deck 1..4 (A..D), track 1..24; index 0 unused
    juce::CriticalSection lock; // claims only; audio paths are lock-free
};

} // namespace keisoplug
