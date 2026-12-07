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

    GroupState groups[4]; // index 0 unused (Off), 1=A, 2=B, 3=C
    juce::CriticalSection lock;
};

} // namespace keisoplug
