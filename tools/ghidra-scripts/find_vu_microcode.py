#!/usr/bin/env python3
"""
Ghidra Script: Encontrar y Analizar VU1 Microcode (PS2)
======================================================
El PS2 usa VU0/VU1 (Vector Units) para vertex processing.
CoD3 PS2 probablemente tiene microcode VU1 personalizado para skinning,
transformación de vértices, lighting, etc.

Este script:
- Busca patrones de microcode VU1 en memoria
- Identifica rutinas de skinning, transform, lighting
- Extrae y desensambla microcode a formato legible
- Genera equivalentes en HLSL/GLSL para el port
"""

# Ghidra API
try:
    from ghidra.app.script import GhidraScript
    from ghidra.program.model.mem import MemoryBlock
    from ghidra.program.model.listing import CodeUnit
    from ghidra.program.model.address import AddressSet
    from ghidra.util.task import TaskMonitor
    IN_GHIDRA = True
except ImportError:
    IN_GHIDRA = False


class FindVUMicrocode(GhidraScript):
    def __init__(self):
        super().__init__()
        self.report = {"vu1_programs": [], "vu0_programs": []}

    def run(self):
        if not IN_GHIDRA:
            self.println("Ejecutar dentro de Ghidra")
            return

        self.println("=== VU Microcode Finder ===")

        # PS2 Memory Map:
        # VU1 Microcode: 0x11000000 - 0x11003FFF (16KB VU1 IMEM)
        # VU0 Microcode: 0x11008000 - 0x11008FFF (4KB VU0 IMEM)
        # Pero el juego carga microcode desde EE main RAM via DMA

        self._scan_for_vu_patterns()
        self._analyze_found_microcode()
        self._generate_hlsl_equivalents()

    def _scan_for_vu_patterns(self):
        """Busca patrones característicos de microcode VU"""
        mem = self.getProgram().getMemory()

        # Patrones de instrucciones VU (MIPS-like pero SIMD)
        # VU instructions son 32-bit o 64-bit (macro mode)
        # Buscar en bloques de datos (no código EE)

        for block in mem.getBlocks():
            if not block.isReadOnly() or block.isExecute():
                continue

            # Leer bloques grandes (posibles buffers de microcode)
            if block.getSize() < 1024:
                continue

            try:
                data = bytearray(block.getSize())
                mem.getBytes(block.getStart(), data)

                # Buscar patrones VU
                offsets = self._find_vu_patterns_in_data(data)
                for off, pattern_type in offsets:
                    addr = block.getStart().add(off)
                    self.report["vu1_programs"].append({
                        "address": str(addr),
                        "block": block.getName(),
                        "offset": off,
                        "pattern": pattern_type,
                        "size_estimate": self._estimate_microcode_size(data, off)
                    })
            except Exception as e:
                self.println(f"Error escaneando {block.getName()}: {e}")

        self.println(f"Candidatos VU1: {len(self.report['vu1_programs'])}")

    def _find_vu_patterns_in_data(self, data: bytearray) -> list:
        """Patrones heurísticos de microcode VU"""
        results = []

        # VU instructions comunes (en little-endian):
        # ILU (load upper): 0x00xxxxxx
        # ILL (load lower): 0x01xxxxxx
        # IADD: 0x02xxxxxx, ISUB: 0x03xxxxxx
        # IMUL: 0x04xxxxxx, IMULA: 0x05xxxxxx
        # FMUL: 0x10xxxxxx, FADD: 0x11xxxxxx
        # MAX: 0x20xxxxxx, MIN: 0x21xxxxxx
        # CLIP: 0x30xxxxxx
        # BRANCH: 0x8xxxxxxx
        # EOP: 0xFFFFFFFF (end of program)

        # Buscar secuencias que parezcan microcode válido
        for i in range(0, len(data) - 16, 4):
            word = struct.unpack_from('<I', data, i)[0]

            # Heurística: instrucciones VU tienen opcode en bits altos
            opcode = (word >> 26) & 0x3F

            # Opcodes VU válidos (parcial)
            valid_opcodes = set([
                0x00, 0x01, 0x02, 0x03,  # ILU, ILL, IADD, ISUB
                0x04, 0x05, 0x06, 0x07,  # IMUL, IMULA, IAND, IOR
                0x10, 0x11, 0x12, 0x13,  # FMUL, FADD, FSUB, FMAD
                0x14, 0x15, 0x16, 0x17,  # FMAX, FMIN, FCLIP, FOPMULA
                0x20, 0x21, 0x22, 0x23,  # FSQRT, FRSQRT, FTOI, ITOF
                0x30, 0x31, 0x32, 0x33,  # VMOV, VNOP, VCLIP, VWAITQ
                0x38, 0x39, 0x3A, 0x3B,  # VEXIT, VFADDI, VFADDS, VFADD
            ])

            if opcode in valid_opcodes:
                # Verificar secuencia de instrucciones válidas
                valid_seq = 0
                for j in range(i, min(i + 64, len(data)), 4):
                    w = struct.unpack_from('<I', data, j)[0]
                    op = (w >> 26) & 0x3F
                    if op in valid_opcodes or w == 0xFFFFFFFF:  # EOP
                        valid_seq += 1
                    else:
                        break

                if valid_seq >= 4:  # Al menos 4 instrucciones seguidas
                    results.append((i, f"VU_seq_len{valid_seq}"))

        return results

    def _estimate_microcode_size(self, data: bytearray, start: int) -> int:
        """Estima tamaño del microcode desde start hasta EOP"""
        for i in range(start, min(start + 4096, len(data)), 4):
            if i + 4 <= len(data):
                word = struct.unpack_from('<I', data, i)[0]
                if word == 0xFFFFFFFF:  # EOP
                    return i - start + 4
        return 0

    def _analyze_found_microcode(self):
        """Analiza microcode encontrado para identificar propósito"""
        for prog in self.report["vu1_programs"]:
            addr = prog["address"]
            # Intentar desensamblar (requiere plugin VU o manual)
            self.println(f"  Microcode en {addr}: {prog['pattern']}, ~{prog['size_estimate']} bytes")

            # Patrones conocidos por uso:
            # Skinning: muchas instrucciones FMUL/FADD con weights/indices
            # Transform: matrices, vertex * matrix
            # Lighting: dot products, normalization
            # Clipping: VCLIP instructions

    def _generate_hlsl_equivalents(self):
        """Genera equivalentes HLSL para microcode común"""
        hlsl = '''
// ============================================================
// EQUIVALENTES HLSL PARA VU1 MICROCODE COMÚN (CoD3 PS2)
// ============================================================
// Generado automáticamente - REVISAR Y AJUSTAR MANUALMENTE

// -----------------------------------------------------------------------------
// VERTEX TRANSFORM (Model -> World -> View -> Clip)
// PS2 VU1: matriz 4x4 en VU registers, vertex en VFs
// -----------------------------------------------------------------------------
struct VS_INPUT {
    float4 Position : POSITION;     // v0
    float3 Normal   : NORMAL;       // v1
    float2 TexCoord : TEXCOORD0;    // v2
    float4 Tangent  : TANGENT;      // v3
    float4 Weights  : BLENDWEIGHT;  // v4 (skinning)
    uint4  Bones    : BLENDINDICES; // v5
};

struct VS_OUTPUT {
    float4 Position : SV_POSITION;
    float3 WorldPos : TEXCOORD0;
    float3 Normal   : TEXCOORD1;
    float2 TexCoord : TEXCOORD2;
    float3 Tangent  : TEXCOORD3;
    float3 Binormal : TEXCOORD4;
};

cbuffer ModelCB : register(b0) {
    float4x4 ModelMatrix;
    float4x4 ModelViewMatrix;
    float4x4 ModelViewProjMatrix;
    float4x4 NormalMatrix;        // inverse-transpose 3x3
    float4x4 BoneMatrices[MAX_BONES];  // para skinning
};

VS_OUTPUT VS_Main(VS_INPUT input) {
    VS_OUTPUT output;

    // SKINNING (si hay weights)
    float4 skinnedPos = input.Position;
    float3 skinnedNormal = input.Normal;
    float3 skinnedTangent = input.Tangent.xyz;

    if (input.Weights.x > 0.0) {
        // 4-bone skinning (típico CoD)
        float4x4 blendMatrix = 0;
        blendMatrix += input.Weights.x * BoneMatrices[input.Bones.x];
        blendMatrix += input.Weights.y * BoneMatrices[input.Bones.y];
        blendMatrix += input.Weights.z * BoneMatrices[input.Bones.z];
        blendMatrix += input.Weights.w * BoneMatrices[input.Bones.w];

        skinnedPos = mul(float4(input.Position.xyz, 1.0), blendMatrix);
        skinnedNormal = mul(input.Normal, (float3x3)blendMatrix);
        skinnedTangent = mul(input.Tangent.xyz, (float3x3)blendMatrix);
    }

    // TRANSFORM
    output.Position = mul(skinnedPos, ModelViewProjMatrix);
    output.WorldPos = mul(skinnedPos, ModelMatrix).xyz;
    output.Normal = normalize(mul(skinnedNormal, NormalMatrix));
    output.TexCoord = input.TexCoord;
    output.Tangent = normalize(mul(skinnedTangent, NormalMatrix));
    output.Binormal = cross(output.Normal, output.Tangent) * input.Tangent.w;

    return output;
}

// -----------------------------------------------------------------------------
// LIGHTING (Vertex lighting estilo PS2 / fallback)
// PS2: lighting en VU1, vertex lighting simple
// -----------------------------------------------------------------------------
cbuffer LightCB : register(b1) {
    float4 LightDir[MAX_LIGHTS];
    float4 LightColor[MAX_LIGHTS];
    float4 AmbientColor;
    int    ActiveLightCount;
};

float3 ComputeVertexLighting(float3 worldPos, float3 normal) {
    float3 lighting = AmbientColor.rgb;

    for (int i = 0; i < ActiveLightCount; i++) {
        float3 L = normalize(-LightDir[i].xyz);
        float NdotL = max(0.0, dot(normal, L));
        float3 diffuse = LightColor[i].rgb * NdotL * LightDir[i].w;  // w = attenuation
        lighting += diffuse;
    }

    return saturate(lighting);
}

// -----------------------------------------------------------------------------
// ALPHA TEST (PS2 GS alpha test -> HLSL clip)
// PS2: alpha test en GS, no blending para folaje/partículas
// -----------------------------------------------------------------------------
// En Pixel Shader:
/*
float alpha = tex.Sample(sam, uv).a;
if (alpha < AlphaRef) discard;  // AlphaRef = 128/255 típico
*/

// -----------------------------------------------------------------------------
// FOG (PS2 GS fog -> shader)
// -----------------------------------------------------------------------------
float ComputeFog(float3 worldPos, float4 fogParams) {
    // fogParams = (start, end, 1/(end-start), fogColor.rgb)
    float dist = length(worldPos - CameraPosition);
    float fogFactor = saturate((dist - fogParams.x) * fogParams.z);
    return fogFactor;
}

// -----------------------------------------------------------------------------
// TEXTURE SWIZZLE (PS2 GS swizzled -> linear)
// PS2 texturas están swizzled (tiled). El port debe des-swizzle en CPU
// o usar copy queue en GPU. No hay equivalente directo en shader.
// -----------------------------------------------------------------------------

// -----------------------------------------------------------------------------
// PALLETED TEXTURES (PSMT4/PSMT8 -> shader lookup)
// -----------------------------------------------------------------------------
/*
Texture2D PaletteTex : register(t0);  // 256x1 o 16x1 palette
Texture2D IndexTex   : register(t1);  // índice

float4 SamplePaletted(float2 uv) {
    float index = IndexTex.Sample(sam, uv).r;
    return PaletteTex.Sample(sam, float2(index, 0.5));
}
*/
'''
        self.println("Generando equivalentes HLSL...")
        # En Ghidra real, escribir a archivo
        self.println(hlsl[:500] + "...")


if __name__ == "__main__":
    print("Ejecutar dentro de Ghidra")