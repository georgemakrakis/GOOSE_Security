#include "goose_auth.h"
#include "HMAC_SHA256_Auth.h"

GooseAuthResult verifyGooseAuthentication(const GOOSEFrame &goose, const GooseAuthConfig &config, int userVlanTag)
{
    GooseAuthResult result;

    result.authenticated = false;

    result.authenticationInputOffset = 0;
    result.authenticationInputLength = 0;

    // Serial.print("AUTH VALUE OFFSET:");
    // Serial.println(goose.authenticationValueOffset);

    result.authenticationValueOffset =
        goose.authenticationValueOffset;

    result.authenticationValueLength =
        goose.authenticationValueLength;

    if (config.algorithm == GOOSE_AUTH_NONE) {

        result.authenticated = true;

        return result;
    }

    if (config.algorithm != GOOSE_AUTH_HMAC_SHA256) {
        Serial.println("ISSUE WITH NON-COMPATIBLE ALGO");
        return result;
    }

    if (!goose.hasAuthentication){
        Serial.println("ISSUE WITH NOT AUTHENTICATION PRESENT");
        return result;
    }

    if (goose.authenticationValueLength != HMAC_SHA256_TAG_SIZE){
        Serial.println("ISSUE WITH AUTH VALUE LENGTH");
        return result;
    }

    // --------------------------------------------------
    // Authentication starts at EtherType.
    //
    // This matches:
    //
    // message = self->buffer + 16
    //
    // in the libiec61850 publisher.
    // --------------------------------------------------
    Serial.print("VLAN USAGE: ");
    Serial.println(userVlanTag);
    
    if (userVlanTag == 0) {
        result.authenticationInputOffset = GOOSE_ETHERTYPE_OFFSET - 4;
    }
    else {
        result.authenticationInputOffset = GOOSE_ETHERTYPE_OFFSET;
    }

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
    if (userVlanTag == 0) {
        result.authenticationInputLength =
            goose.authenticationValueOffset -
            (GOOSE_ETHERTYPE_OFFSET - 4) -
            2;
    }
    else {
        result.authenticationInputLength =
            goose.authenticationValueOffset -
            GOOSE_ETHERTYPE_OFFSET -
            2;
    }

    if (result.authenticationInputLength == 0){
        Serial.println("ISSUE WITH AUTH INPUT LENGTH");
        return result;
    }
    
    // result.authenticationInputLength += 8;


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