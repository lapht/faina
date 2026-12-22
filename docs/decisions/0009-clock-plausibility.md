# 0009 Clock plausibility

A console clock can be wrong. Certificate expiry is judged only when the wall clock is
between the build time minus 2 days and the build time plus 15 years
(`isClockPlausible()`; the build time comes from CMake's `TIMESTAMP`, which honours
`SOURCE_DATE_EPOCH`). Otherwise Faina reports `clock_unreliable` and does not call a
certificate expired or not yet valid. mbedTLS's own time checks are masked out of the
chain verification for the same reason.
