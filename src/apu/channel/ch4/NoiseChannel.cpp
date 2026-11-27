//
// Created by katzenlord on 17.10.26.
//

#include "NoiseChannel.h"

void NoiseChannel::reset() {
    writeRegister(1, 0xFF, false);
    writeRegister(2, 0x00, false);
    writeRegister(3, 0x00, false);
    writeRegister(4, 0xBF, false);
}

void NoiseChannel::writeRegister(int reg, uint8_t value, bool shouldExtraClock) {
    regs[reg] = value;
    switch (reg) {
        case 1: {
            lengthCounter = 64 - (regs[reg] & 0x3F);
            return;
        }
        case 2: {
            initialVolume = (regs[reg] >> 4) & 0x0F;
            envelopeIncrease = (regs[reg] & 0x08) != 0;
            envelopePace = regs[reg] & 0x07;

            dacEnabled = (regs[reg] & 0xF8) != 0;
            if (!dacEnabled)
                enabled = false;
            return;
        }
        case 3: {
            clockShift = (regs[reg] >> 4) & 0x0F;
            LSFRWidth = (regs[reg] & 0x08) != 0;
            divider = regs[reg] & 0x07;
            return;
        }
        case 4: {
            const bool oldLengthEnabled = lengthEnabled;

            lengthEnabled = (regs[reg] & 0x40) != 0;

            if (!oldLengthEnabled &&
                lengthEnabled &&
                shouldExtraClock &&
                lengthCounter > 0) {
                lengthCounter--;

                if (lengthCounter == 0)
                    enabled = false;
                }

            if (regs[reg] & 0x80) {
                if (lengthCounter == 0) {
                    lengthCounter = 64;

                    if (lengthEnabled && shouldExtraClock)
                        lengthCounter--;
                }
                enabled = dacEnabled;
                volume = initialVolume;
                envelopeTimer = envelopePace;
                envelopeRunning = envelopePace != 0;
                LSFR = 0x7FFF;
                timer = NOISE_DIVISORS[divider] << clockShift;
            }
            return;
        }
        default: return;
    }
}

void NoiseChannel::writeLengthOnly(uint8_t value) {
    lengthCounter = 64 - (value & 0x3F);
}

uint8_t NoiseChannel::readRegister(int reg) const {
    switch (reg) {
        case 2: return regs[reg];
        case 3: return regs[reg];
        case 4: return regs[reg] | 0xBF;
        default: return 0xFF;
    }
}

void NoiseChannel::tick(int cycles) {
    if (!enabled || !dacEnabled)
        return;

    timer -= cycles;

    while (timer <= 0) {
        timer += NOISE_DIVISORS[divider] << clockShift;
        const uint8_t xorBit = (LSFR & 0x01) ^ ((LSFR >> 1) & 0x01);
        LSFR >>= 1;
        LSFR |= static_cast<uint16_t>(xorBit) << 14;

        if (LSFRWidth) {
            LSFR &= ~(1 << 6);
            LSFR |= xorBit << 6;
        }
    }
}

float NoiseChannel::getSample() const {
    if (!enabled || !dacEnabled)
        return 0.0f;

    bool high = !(LSFR & 0x01);

    return high
        ? static_cast<float>(volume) / 15.0f * OUTPUT_VOLUME
        : -static_cast<float>(volume) / 15.0f * OUTPUT_VOLUME;
}

void NoiseChannel::clockLength() {
    if (!lengthEnabled)
        return;

    if (lengthCounter > 0) {
        lengthCounter--;
        if (lengthCounter == 0)
            enabled = false;
    }
}

void NoiseChannel::clockEnvelope() {
    if (!envelopeRunning)
        return;

    if (envelopeTimer > 0)
        envelopeTimer--;

    if (envelopeTimer != 0)
        return;

    envelopeTimer = (envelopePace == 0) ? 8 : envelopePace;

    if (envelopeIncrease) {
        if (volume < 15) {
            volume++;
        } else {
            envelopeRunning = false;
        }
    } else {
        if (volume > 0) {
            volume--;
        } else {
            envelopeRunning = false;
        }
    }
}

void NoiseChannel::powerOff() {
    regs.fill(0);

    enabled = false;
    dacEnabled = false;

    timer = 0;
    lengthCounter = 0;
    lengthEnabled = false;

    initialVolume = 0;
    volume = 0;

    envelopeTimer = 0;
    envelopePace = 0;
    envelopeIncrease = false;
    envelopeRunning = false;

    clockShift = 0;
    LSFRWidth = false;
    divider = 0.0;
    LSFR = 0;

    leftEnabled = false;
    rightEnabled = false;
}
