// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ay8910.c
//      Purpose :   The AY-3-8910 sound chip.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Registers :
//
//      0-5     Tone periods of A, B and C : low 8 bits, then high 4
//      6       Noise period (5 bits)
//      7       Bits 0-2 no tone, 3-5 no noise (A, B and C), 6-7 ports A and B are outputs
//      8-10    Volumes of A, B and C : bits 0-3, or bit 4 for the envelope's
//      11,12   Envelope period, low then high
//      13      Envelope shape : bit 0 hold, 1 alternate, 2 attack, 3 continue
//      14,15   Ports A and B
//

#include <string.h>
#include "ay8910_module.h"

static const uint8_t masks[16] = {
    0xFF,0x0F,0xFF,0x0F,0xFF,0x0F,0x1F,0xFF,0x1F,0x1F,0x1F,0xFF,0xFF,0x0F,0xFF,0xFF
};
static const int16_t volumes[16] = {                                                // About 3dB a step
    0,6,9,13,19,27,39,56,80,116,166,239,344,495,712,1023
};

/**
 * @brief      Reset : silent, with every tone and noise off.
 */
void AYReset(AYCHIP *chip) {
    memset(chip,0,sizeof(AYCHIP));
    chip->registers[7] = 0x3F;
    chip->noiseShift = 1;
}

uint8_t AYRegisterMask(int reg) { return masks[reg & 15]; }

/**
 * @brief      Write a register.
 */
void AYWrite(AYCHIP *chip,int reg,uint8_t data) {
    chip->registers[reg & 15] = data & masks[reg & 15];
    if (reg == 13) chip->envelopeRestart = true;                                    // (It does at the envelope's next step.)
}

/**
 * @brief      The envelope's next step.
 */
static void KEEPINRAM(_EnvelopeStep)(AYCHIP *chip) {
    uint8_t shape = chip->registers[13];
    bool hold = (shape & 1) != 0,alternate = (shape & 2) != 0,attack = (shape & 4) != 0,go = (shape & 8) != 0;
    chip->envelopeVolume = chip->envelopeUp ? 15 - chip->envelopeStep : chip->envelopeStep;
    if (!chip->envelopeStopped) {
        if (chip->envelopeStep != 0) chip->envelopeStep--;
        else {                                                                      // The end of a cycle
            if (!go || hold) chip->envelopeStopped = true; else chip->envelopeStep = 15;
            if (go ? alternate : attack) chip->envelopeUp = !chip->envelopeUp;
        }
    }
    if (chip->envelopeRestart) {
        chip->envelopeRestart = false;
        chip->envelopeStep = 15;chip->envelopeUp = attack;chip->envelopeStopped = false;
    }
}

/**
 * @brief      One count of all the counters.
 */
void KEEPINRAM(AYTick)(AYCHIP *chip) {
    const uint8_t *r = chip->registers;
    for (int c = 0;c < 3;c++) {                                                     // Tones
        if (chip->toneCount[c] >= (r[c*2] | (r[c*2+1] << 8))) {
            chip->toneCount[c] = 0;chip->toneOutput[c] ^= 1;
        } else chip->toneCount[c]++;
    }
    if (chip->noiseCount >= r[6]) {                                                 // Noise
        chip->noiseCount = 0;
        if (chip->noiseHalf) {
            uint32_t n = chip->noiseShift;
            chip->noiseShift = (n >> 1) | (((n ^ (n >> 3)) & 1) << 16);
        }
        chip->noiseHalf = !chip->noiseHalf;
    } else chip->noiseCount++;
    if (chip->envelopeCount >= (r[11] | (r[12] << 8)) * 2) {                        // Envelope
        chip->envelopeCount = 0;
        _EnvelopeStep(chip);
    } else chip->envelopeCount++;
}

/**
 * @brief      Add the chip's sound to a stereo mix : A is mostly on the left, C on the right.
 *
 * @param      left   Added to : up to 5115
 * @param      right  The same
 */
void KEEPINRAM(AYOutput)(const AYCHIP *chip,int32_t *left,int32_t *right) {
    const uint8_t *r = chip->registers;
    int level[3];
    int noise = chip->noiseShift & 1;
    for (int c = 0;c < 3;c++) {
        int on = (chip->toneOutput[c] | (r[7] >> c)) & (noise | (r[7] >> (c + 3))) & 1;
        int volume = (r[8+c] & 0x10) ? chip->envelopeVolume : r[8+c] & 15;
        level[c] = on ? volumes[volume] : 0;
    }
    *left += level[0] * 2 + level[1] * 2 + level[2];
    *right += level[0] + level[1] * 2 + level[2] * 2;
}
