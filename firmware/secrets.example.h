// Copy this file to firmware/helmet/secrets.h and firmware/bike/secrets.h and edit.
// secrets.h is git-ignored. Use the SAME key in both sketches.
#pragma once
#define SH_HMAC_KEY "change-this-32-character-secret!!"   // shared secret for the wear signal
#define SH_ALERT_NUMBER "+91XXXXXXXXXX"                    // emergency contact (helmet only)
