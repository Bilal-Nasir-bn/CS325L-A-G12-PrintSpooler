// jam_recovery.h - the two ways to continue after a paper jam (M6).
#ifndef JAM_RECOVERY_H
#define JAM_RECOVERY_H

enum JamMode { JAM_RESTART, JAM_RESUME };

int nextPageAfterJam(int mode, int lastDonePage);

#endif
