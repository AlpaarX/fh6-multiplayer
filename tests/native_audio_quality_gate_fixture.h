#pragma once
/* Exact supported-build render gate291918c..29191a5, captured O_RDONLY.
 * R13b=0, RDX=frame. A zero frame251 takes the native stop branch.
 * Fixture preserves R13 and places return stubs at unchanged branch targets.
 * SHA256: 4c544a23a5182ba451ca9d6e6a3183ace183ed11678bbf38cc56cf79453d7668 */
static const unsigned char native_audio_quality_gate_bytes[]={
    0x44,0x38,0xaa,0x6b,0x02,0x00,0x00,0x0f,0x85,0x12,0x15,0x00,0x00,0x44,0x38,0xaa,0x51,0x02,0x00,0x00,0x0f,0x84,0x05,0x15,0x00,0x00
};
#define AUDIO_QUALITY_GATE_FALSE_OFFSET 0x151fu
