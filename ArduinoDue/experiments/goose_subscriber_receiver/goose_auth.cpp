#include "goose_auth.h"
#include "HMAC_SHA256_Auth.h"

GooseAuthResult verifyGooseAuthentication(const GOOSEFrame &goose, const GooseAuthConfig &config)
{
    GooseAuthResult result;

    result.authenticated = false;

    result.authenticationInputOffset = 0;
    result.authenticationInputLength = 0;

    result.authenticationValueOffset =
        goose.authenticationValueOffset;

    result.authenticationValueLength =
        goose.authenticationValueLength;

    if (config.algorithm == GOOSE_AUTH_NONE) {

        result.authenticated = true;

        return result;
    }

    if (config.algorithm != GOOSE_AUTH_HMAC_SHA256)
        return result;

    if (!goose.hasAuthentication)
        return result;

    if (goose.authenticationValueLength != HMAC_SHA256_TAG_SIZE)
        return result;

    // --------------------------------------------------
    // Authentication starts at EtherType.
    //
    // This matches:
    //
    // message = self->buffer + 16
    //
    // in the libiec61850 publisher.
    // --------------------------------------------------

    result.authenticationInputOffset =
        GOOSE_ETHERTYPE_OFFSET;

    // --------------------------------------------------
    // The HMAC stops immediately before:
    //
    // 8F 20
    //
    // AuthenticationValue.
    //
    // Therefore the 0x8F tag and its length byte are NOT
    // authenticated.
    // --------------------------------------------------

    result.authenticationInputLength =
        goose.authenticationValueOffset -
        GOOSE_ETHERTYPE_OFFSET -
        2;

    if (result.authenticationInputLength == 0)
        return result;

    const uint8_t *authenticationInput =
        goose.frame +
        result.authenticationInputOffset;

    const uint8_t *receivedTag =
        goose.frame +
        goose.authenticationValueOffset;

    result.authenticated =
        verifyHMACSHA256(
            authenticationInput,
            result.authenticationInputLength,
            config.key,
            config.keyLength,
            receivedTag
        );

    return result;
}