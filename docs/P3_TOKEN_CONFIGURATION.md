# Demonstration token configuration

No historical fake-broker token is approved or shipped as a default. Supply FLOOD_TOKEN_SENSOR, FLOOD_TOKEN_ACTUATOR, FLOOD_TOKEN_TELEMETRY and FLOOD_TOKEN_HARNESS as nonzero uint32 values through build configuration. Use the same mapping across processes. P1 requires P1_SENSOR_TOKEN_VALUE; the Makefile maps it to FLOOD_TOKEN_SENSOR without editing P1.

Actual demonstration values require group agreement and remain outside version control. Missing configuration must fail production builds, not silently substitute a token. Independent ABI/CRC tests need no approved token; a clearly labelled test-only value may be supplied to compile P1 compatibility tests. These static tokens demonstrate source checking, not cryptographic authentication.
