// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound.c
//      Purpose :   Tests the AYs, the DAC and the beeper (on the PC).
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      sound [part ...] : a part is ay, writes, mix, frequency or envelope. With none, all.
//
//      ay          The chip against a simple version here, which counts everything one at a
//                  time, with random registers written at random times.
//      The others  The whole of the machine's sound, as it is played.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ay8910_module.h"
#include "aquarius_module.h"
#include "aquarius_module_local.h"

#define RATE    (48000)
#define CLOCK   (3579545.0)

int SNDGetSampleFrequency(void) { return RATE; }

static int passed = 0,failed = 0;

static void Check(bool ok,const char *name,double got,double wanted) {
    if (ok) { passed++;return; }
    failed++;
    printf("FAIL %s : %g not %g\n",name,got,wanted);
}

// *******************************************************************************************
//
//                                     The simple chip
//
// *******************************************************************************************

static const int volumes[16] = { 0,6,9,13,19,27,39,56,80,116,166,239,344,495,712,1023 };

typedef struct {
    uint8_t r[16];
    int tone[3],out[3],noise,half,shift,envelope,step,up,stopped,restart,volume;
} SIMPLE;

static void SimpleCount(SIMPLE *s,int32_t *left,int32_t *right) {
    for (int c = 0;c < 3;c++) {
        if (s->tone[c] >= (s->r[c*2] | s->r[c*2+1] << 8)) { s->tone[c] = 0;s->out[c] ^= 1; } else s->tone[c]++;
    }
    if (s->noise >= s->r[6]) {
        s->noise = 0;
        if (s->half) s->shift = s->shift >> 1 | ((s->shift ^ s->shift >> 3) & 1) << 16;
        s->half ^= 1;
    } else s->noise++;
    if (s->envelope >= (s->r[11] | s->r[12] << 8) * 2) {
        int shape = s->r[13];
        s->envelope = 0;
        s->volume = s->up ? 15 - s->step : s->step;
        if (!s->stopped) {
            if (s->step != 0) s->step--;
            else {
                if (!(shape & 8) || (shape & 1)) s->stopped = 1; else s->step = 15;
                if ((shape & 8) ? (shape & 2) : (shape & 4)) s->up ^= 1;
            }
        }
        if (s->restart) { s->restart = s->stopped = 0;s->step = 15;s->up = (shape & 4) != 0; }
    } else s->envelope++;
    int v[3];
    for (int c = 0;c < 3;c++) {
        int on = (s->out[c] || (s->r[7] >> c & 1)) && ((s->shift & 1) || (s->r[7] >> (c + 3) & 1));
        v[c] = on ? volumes[(s->r[8+c] & 16) ? s->volume : s->r[8+c] & 15] : 0;
    }
    *left += 2 * v[0] + 2 * v[1] + v[2];*right += v[0] + 2 * v[1] + 2 * v[2];
}

static void TestAY(void) {
    for (int run = 0;run < 400;run++) {
        AYCHIP chip;SIMPLE simple = { .shift = 1 };
        AYReset(&chip);simple.r[7] = 0x3F;
        bool small = run & 1;                                                       // Short periods, or any
        long wrong = -1;
        for (int block = 0;block < 6000 && wrong < 0;block++) {
            if (rand() % 20 == 0) {
                int r = rand() % 14,data = rand() & 255;
                if (small && (r == 0 || r == 2 || r == 4 || r == 11)) data &= 15;
                if (small && (r == 1 || r == 3 || r == 5 || r == 12)) data = 0;
                AYWrite(&chip,r,data);
                simple.r[r] = data & AYRegisterMask(r);
                if (r == 13) simple.restart = 1;
            }
            int counts = rand() % ((rand() & 7) ? 6 : 700);
            int32_t l1 = 0,r1 = 0,l2 = 0,r2 = 0;
            AYRun(&chip,counts,&l1,&r1);
            for (int i = 0;i < counts;i++) SimpleCount(&simple,&l2,&r2);
            if (l1 != l2 || r1 != r2) wrong = block;
        }
        Check(wrong < 0,"AY against the simple one, block",wrong,-1);
    }
}

// *******************************************************************************************
//
//                                     The whole sound
//
// *******************************************************************************************

#define BLOCK   (240)                                                               // Frames made at a time, 5ms

static int16_t sound[RATE * 12][2];

static void Write(int chip,int r,int data) { AQSoundWrite(chip,true,r);AQSoundWrite(chip,false,data); }

static void Make(int start,int frames) {                                            // The machine and the sound, together
    static double owed = 0;
    for (int i = 0;i < frames;i += BLOCK) {
        owed += BLOCK * CLOCK / RATE;
        AQSoundAdvance((int)owed);owed -= (int)owed;
        AQSoundRender(sound[start + i],BLOCK);
    }
}

static void Settle(void) { AQSoundReset();Make(0,RATE * 2); }                       // (The average has to die away.)

static double Frequency(int start,int frames,int side) {                            // From when it first and last rises
    double first = -1,last = 0;
    int count = -1,mean = 0;
    int low = 40000,high = -40000;
    for (int i = start;i < start + frames;i++) { low = fmin(low,sound[i][side]);high = fmax(high,sound[i][side]); }
    mean = (low + high) / 2;
    int quarter = (high - low) / 8;
    bool under = false;
    for (int i = start + 1;i < start + frames;i++) {
        int a = sound[i-1][side] - mean,b = sound[i][side] - mean;
        if (b < -quarter) under = true;
        if (under && a < 0 && b >= 0) {
            last = i - 1 + (double)-a / (b - a);
            if (first < 0) first = last;
            count++;under = false;
        }
    }
    return count > 0 ? count / (last - first) * RATE : 0;
}

static void TestFrequency(void) {
    static const int periods[] = { 4095,2000,1015,507,253,126,63,31,15 };
    char name[64];
    for (int n = 0;n < 9;n++) {
        for (int channel = 0;channel < 6;channel++) {
            int chip = channel / 3,c = channel % 3;
            Settle();
            Write(chip,c * 2,periods[n] & 255);Write(chip,c * 2 + 1,periods[n] >> 8);
            Write(chip,7,0x3F & ~(1 << c));Write(chip,8 + c,15);
            Make(0,RATE * 3);
            double wanted = CLOCK / 32 / (periods[n] + 1),got = Frequency(RATE / 2,RATE * 5 / 2,c == 2);
            sprintf(name,"AY%d %c, period %d",chip + 1,'A' + c,periods[n]);
            Check(fabs(got / wanted - 1) < 0.001,name,got,wanted);
        }
    }
}

static double Size(int side) {                                                      // Of a square wave, once it has settled
    int low = 40000,high = -40000;
    for (int i = RATE * 3 / 4;i < RATE;i++) { low = fmin(low,sound[i][side]);high = fmax(high,sound[i][side]); }
    return high - low;
}

static void TestMix(void) {
    static const int parts[3][2] = { { 2,1 },{ 2,2 },{ 1,2 } };
    char name[64];
    for (int channel = 0;channel < 6;channel++) {
        for (int v = 0;v < 16;v++) {
            int chip = channel / 3,c = channel % 3;
            Settle();
            Write(chip,c * 2,99);
            Write(chip,7,0x3F & ~(1 << c));Write(chip,8 + c,v);
            Make(0,RATE);
            for (int side = 0;side < 2;side++) {
                double wanted = volumes[v] * parts[c][side] * 2;
                sprintf(name,"AY%d %c %s, volume %d",chip + 1,'A' + c,side ? "right" : "left",v);
                Check(fabs(Size(side) - wanted) <= 4 + wanted * 0.02,name,Size(side),wanted);
            }
        }
    }
    Settle();                                                                       // Everything, on and off together, at
    for (int i = 0;i < RATE;i += BLOCK) {                                           // its loudest : it mustn't be cut off.
        bool on = (i / BLOCK) & 1;
        for (int n = 0;n < 6;n++) Write(n / 3,8 + n % 3,on ? 15 : 0);
        AQSoundDAC(on ? 255 : 0);AQSoundBeeper(on);
        Make(i,BLOCK);
    }
    Check(fabs(Size(0) - 30666) < 2000 && fabs(Size(1) - 30666) < 2000,"all as loud as they go",Size(0),30666);
}

static void TestWrites(void) {                                                      // A square wave from the DAC, and the beeper,
    for (int which = 0;which < 2;which++) {                                         // by writes at exact times
        static const int halves[] = { 1789,447,227 };                               // T-states : 1000, 4004 and 7884Hz
        for (int n = 0;n < 3;n++) {
            Settle();
            int half = halves[n],on = 0,next = half;
            long now = 0;
            double owed = 0;
            for (int i = 0;i < RATE;i += BLOCK) {
                owed += BLOCK * CLOCK / RATE;
                while (next <= now + (long)owed) {
                    int go = next - now;
                    AQSoundAdvance(go);now += go;owed -= go;
                    on = !on;next += half;
                    if (which) AQSoundBeeper(on); else AQSoundDAC(on ? 255 : 0);
                }
                AQSoundAdvance((int)owed);now += (int)owed;owed -= (int)owed;
                AQSoundRender(sound[i],BLOCK);
            }
            double wanted = CLOCK / 2 / half,got = Frequency(RATE / 4,RATE / 2,0);
            Check(fabs(got / wanted - 1) < 0.001,which ? "beeper frequency" : "DAC frequency",got,wanted);
            if (n == 0) Check(fabs(Size(1) - (which ? 2046 : 8160)) < 200,which ? "beeper size" : "DAC size",Size(1),which ? 2046 : 8160);
        }
    }
}

//
//      The 16 envelopes, as the AY's data sheet draws them : the volume of each step of the
//      first 4 cycles, by channel B with no tone or noise.
//
static void TestEnvelope(void) {
    static const char *shapes[16] = {                                               // \ and / a cycle, _ low, - high
        "\\___","\\___","\\___","\\___","/___","/___","/___","/___",
        "\\\\\\\\","\\___","\\/\\/","\\---","////","/---","/\\/\\","/___"
    };
    char name[64];
    for (int shape = 0;shape < 16;shape++) {
        AYCHIP chip;
        AYReset(&chip);
        AYWrite(&chip,11,49);AYWrite(&chip,9,16);AYWrite(&chip,13,shape);
        int step = 49 * 2 + 1;                                                      // Counts a step
        int32_t left = 0,right = 0;
        AYRun(&chip,step * 2 - step / 2,&left,&right);                              // It restarts at one step, shows at the next.
        for (int i = 0;i < 64;i++) {
            left = right = 0;
            AYRun(&chip,step - 1,&left,&right);
            left = right = 0;
            AYRun(&chip,1,&left,&right);
            int n = i % 16;
            char c = shapes[shape][i / 16];
            int wanted = volumes[c == '\\' ? 15 - n : c == '/' ? n : c == '-' ? 15 : 0] * 2;
            sprintf(name,"envelope %d, step %d",shape,i);
            Check(left == wanted && right == wanted,name,left,wanted);
        }
    }
}

int main(int argc,char *argv[]) {
    static const struct { const char *name;void (*test)(void); } parts[] = {
        { "ay",TestAY },{ "envelope",TestEnvelope },{ "writes",TestWrites },{ "mix",TestMix },{ "frequency",TestFrequency }
    };
    for (int i = 0;i < 5;i++) {
        bool wanted = argc < 2;
        for (int j = 1;j < argc;j++) if (strcmp(argv[j],parts[i].name) == 0) wanted = true;
        if (wanted) parts[i].test();
    }
    printf("Sound : %d passed, %d failed\n",passed,failed);
    return failed != 0 || passed == 0;
}
