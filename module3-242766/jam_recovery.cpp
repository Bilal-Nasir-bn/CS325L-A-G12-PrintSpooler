// jam_recovery.cpp - restart from page 1 vs resume from the last done page (M6).
#include "jam_recovery.h"

using namespace std;

// Returns the page to print next after a jam was cleared.
// Restart: throw everything away and begin with page 1 again.
// Resume:  keep the finished pages and continue after the last one.
int nextPageAfterJam(int mode, int lastDonePage)
{
    if (mode == JAM_RESTART)
        return 1;
    return lastDonePage + 1;
}
