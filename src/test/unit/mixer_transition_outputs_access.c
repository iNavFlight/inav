#include "platform.h"

// The test platform defaults to one profile. Exercise transitions with the two-profile layout.
#undef MAX_MIXER_PROFILE_COUNT
#define MAX_MIXER_PROFILE_COUNT 2
#include "flight/mixer_profile.c"

void testResetMixerTransitionRuntime(void)
{
    manualTransitionModeWasActive = false;
    manualTransitionReadyForEdge = true;
    manualTransitionSessionMode = MIXER_TRANSITION_MANUAL_SESSION_NONE;
    manualFwToMcProtectionLatched = false;
    manualFwToMcProtectionTransitionActive = false;
    fwToMcProtectionAirspeedConfirmed = false;
    fwToMcProtectionAirspeedConfirmation = (mixerTransitionConditionConfirmationState_t){0};
    mixerTransitionServoInput = 0;
    navigationProfileSwitchWasOwned = false;
    navigationProfileHandbackPending = false;
    manualProfileSwitchAutoTransitionActive = false;
    isMixerTransitionMixing = false;
    isMixerTransitionMixing_requested = false;
}
