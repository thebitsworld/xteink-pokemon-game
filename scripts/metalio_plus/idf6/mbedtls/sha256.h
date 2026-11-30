// ESP32-S31 builds (env metalio_plus, IDF 6.1, mbedTLS 4): the legacy sha256 API moved to mbedtls/private/ and is
// declared only with MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS. On the include path of that env only; the other envs keep
// IDF 5.5's own mbedtls/sha256.h.
#pragma once
#ifndef MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS
#endif
#include <mbedtls/private/sha256.h>
