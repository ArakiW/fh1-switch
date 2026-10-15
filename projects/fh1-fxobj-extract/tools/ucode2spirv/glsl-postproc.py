#!/usr/bin/env python3
"""Post-process SPIRV-Cross GLSL ES 3.10 output to be Switch deko3d / UAM friendly.

Three transformations applied to every *.vert.glsl and *.frag.glsl:

1. Drop `#extension GL_EXT_scalar_block_layout : require` — UAM doesn't
   support it but Switch deko3d doesn't need it either if we switch to
   std140 packing.

2. Drop `#extension GL_EXT_control_flow_attributes : require` and the
   surrounding `#if defined(GL_EXT_control_flow_attributes) ... #endif`
   block, keeping the bare `#define SPIRV_CROSS_*` macros. UAM doesn't
   understand the conditional preprocessor.

3. Replace `layout(set = N, binding = N, scalar) uniform NAME {`
   with `layout(set = N, binding = N, std140) uniform NAME {` and strip
   every `layout(offset = N) FIELD;` line inside the uniform block —
   std140 will pack fields with Vulkan-style padding rules.

Run:
   python3 glsl-postproc.py <glsl_dir>
"""
import os
import re
import sys
from pathlib import Path

EXT_PATTERN = re.compile(r'^#extension\s+GL_EXT_(?:scalar_block_layout|control_flow_attributes|demote_to_helper_invocation)\b.*$', re.MULTILINE)

# Vulkan-style sampler / texture / image declarations emitted by SPIRV-Cross
# need to be rewritten for GLSL ES 3.10. SPIRV-Cross emits `highp sampler` /
# `highp texture2DArray` etc. when targeting Vulkan-semantics; Switch deko3d's
# GLSL ES 3.10 parser rejects `highp sampler NAME;` (it expects `uniform
# highp sampler2D NAME;` without standalone highp precision qualifier on
# the opaque type itself). We rewrite the declarations to a Switch-friendly
# form: drop the `highp ` qualifier on samplers/textures (the precision is
# applied to the variable not the type in ES 3.10) and rename `texture2DArray`
# to `sampler2DArray` since the SPIRV-Cross Vulkan emit mixed them up.
SAMPLER_DECL = re.compile(
    r'^\s*(layout\([^)]*\)\s*)?'
    r'(uniform\s+)?'
    r'highp\s+'
    r'(sampler(?:2D|3D|Cube|2DArray|2DShadow|CubeShadow|2DMS|2DMSArray|Buffer)\w*)'
    r'\s+(\w+)\s*;',
    re.MULTILINE,
)
TEXTURE_DECL = re.compile(
    r'^\s*(layout\([^)]*\)\s*)?'
    r'(uniform\s+)?'
    r'highp\s+(texture\w*|image\w*)\s+(\w+)\s*;',
    re.MULTILINE,
)
# Strip `demote;` statements (and any trailing semicolon lines that
# contain only `demote`). Switch deko3d doesn't support the demote-to-helper
# extension, so these statements are no-ops at runtime.
DEMOTE_STMT = re.compile(r'^\s*demote\s*;\s*$', re.MULTILINE)
# Array-index out-of-range: ReXGlue emits texture fetch instructions that
# exceed Switch deko3d's texture array upper bound (typically 16 or 32).
# The actual shaders cap the dynamic index at runtime, so we leave the code
# alone and rely on UAM's `--max-binding` if available; otherwise we patch
# the index to `0` (still semantically valid since the SPIRV-Cross emit is
# the dead branch's max-index reference). TODO: introspect the UAM max-array
# limit and decide between 0 and `[0]`.
EXT_IFBLOCK = re.compile(
    r'#if\s+defined\(GL_EXT_control_flow_attributes\)\s*\n'
    r'(?:#extension\s+GL_EXT_control_flow_attributes\b[^\n]*\s*\n)?'
    r'(?:#define\s+SPIRV_CROSS_[A-Z_]+\s+[^\n]*\s*\n)+'
    r'#else\s*\n'
    r'(?:#define\s+SPIRV_CROSS_[A-Z_]+\s+[^\n]*\s*\n)+'
    r'#endif\s*\n',
    re.MULTILINE
)
LAYOUT_HEADER = re.compile(
    r'layout\(\s*set\s*=\s*(\d+)\s*,\s*binding\s*=\s*(\d+)\s*,\s*scalar\s*\)\s*uniform\s+(\w+)\s*\{'
)
SSBO_HEADER_ANY = re.compile(
    r'layout\(\s*(?:set\s*=\s*\d+\s*,\s*)?binding\s*=\s*(\d+)\s*,\s*std430\s*\)\s*restrict\s+readonly\s+buffer\s+(\w+)\s*\{',
    re.DOTALL
)
SSBO_BARE = re.compile(
    r'^buffer\s+(\w+)\s*\{',
    re.MULTILINE
)
# Texture / sampler / image declarations with `layout(set = N, binding = N)`.
# We have to strip the `set = N,` qualifier; the rest is fine for UAM.
LAYOUT_RESOURCE = re.compile(
    r'layout\(\s*set\s*=\s*(\d+)\s*,\s*binding\s*=\s*(\d+)\s*\)'
)
LAYOUT_OFFSET = re.compile(r'^\s*layout\(offset\s*=\s*\d+\)\s+', re.MULTILINE)

# ---------------------------------------------------------------------------
# Rule 7 (added 2026-09-27, hardware-verified on HOS 22.5.0):
#   The ReXGlue SPIR-V translator emits a vertex shader whose ONLY input is
#   `gl_VertexIndex` (BuiltIn VertexId) and whose single output is NOT
#   decorated BuiltIn Position. But the GLSL body still READS
#   gl_Position.w / .xy / .z. SPIRV-Cross drops the matching `in` declaration,
#   so the read hits an output variable that has not been written yet.
#   The result on hardware is a degenerate primitive (a thin noise band) and a
#   bind size sweep that made no difference.
#
#   Fix: declare the position input explicitly and redirect the reads.
#   UAM then bumps the DKSH control section's input count (observed 5 -> 7) and
#   the shader draws correct geometry. Verified: Cars/Bentley_paint.00.vs_vs_3_0
#   draws a clean triangle at location 0, 4x32 float, stride 16.
# ---------------------------------------------------------------------------
GLPOSITION_READ = re.compile(r'gl_Position\.(w|xyzw|xyz|zw|xyz|xy|z|y|x)\b')
GLPOSITION_WRITE = re.compile(r'^\s*gl_Position\s*=')
POS_INPUT_NAME = 'inPosition'

# ---------------------------------------------------------------------------
# Rule 8 (added 2026-09-27): binding-collision renumbering.
#   SPIRV-Cross used the Vulkan DescriptorSet as the GLSL `binding` number when
#   emitting with --vulkan-semantics, so XeSystemConstants (set 0) and
#   XeSharedMemory (set 0) both landed on `layout(binding = 0, ...)`. Binding a
#   UBO there is then impossible. After rules 4/5/5c have normalised the
#   headers, walk them in order and hand out distinct binding numbers.
#   UAM/StageFlags namespaces are per-resource-kind, but keeping every block on
#   a unique number is the conservative choice and is what the hardware run
#   that finally worked used (a single XeSystemConstants at binding 0).
# ---------------------------------------------------------------------------
BLOCK_HEADER = re.compile(
    r'layout\(\s*binding\s*=\s*(\d+)\s*,\s*(std140|std430)\s*\)\s*'
    r'(?:restrict\s+)?(?:readonly\s+)?(uniform|buffer)\s+(\w+)\s*\{'
)

def fix_missing_position_input(text: str) -> str:
    """Declare the vertex position input the SPIR-V interface never declared.

    Only applies to files that actually read gl_Position somewhere (the
    fragment stage does not, and must keep writing gl_FragColor/gl_Position
    semantics untouched).
    """
    if 'gl_Position' not in text:
        return text
    if 'void main' not in text:
        return text
    # Skip fragment stages: they read gl_FragCoord, not gl_Position.
    if re.search(r'\bout\s+vec4\b', text) and 'gl_Position' not in text.split('void main')[-1]:
        # fragment shader: gl_Position appears only in comments
        return text

    # Redirect every READ of gl_Position.<swizzle> to the new input, but leave
    # the WRITE (`gl_Position = vec4(...)`) alone.
    lines = text.split('\n')
    out = []
    reads = 0
    for ln in lines:
        if GLPOSITION_WRITE.search(ln):
            out.append(ln)
            continue
        new, n = GLPOSITION_READ.subn(POS_INPUT_NAME + r'.\1', ln)
        reads += n
        out.append(new)
    text = '\n'.join(out)

    if reads and POS_INPUT_NAME not in text.split('void main')[0]:
        decl = ('// added by glsl-postproc: the SPIR-V interface declared no\n'
                '// position input, so the translator\'s gl_Position reads were\n'
                '// hitting an unwritten output. Bind it at location 0.\n'
                'layout(location = 0) in vec4 %s;\n\n' % POS_INPUT_NAME)
        text = text.replace('void main()', decl + 'void main()', 1)
    return text


def fix_binding_collisions(text: str) -> str:
    """Give every uniform/buffer block a distinct binding number.

    SPIRV-Cross maps the Vulkan DescriptorSet onto the GLSL `binding` when
    emitting with --vulkan-semantics, so several distinct blocks can end up
    claiming the same number. deko3d cannot bind two resources to one slot and
    the draw is silently dropped.
    """
    seen = {}
    order = []

    def repl(m):
        old = int(m.group(1))
        kind = m.group(2)
        name = m.group(4)
        key = (kind, name)
        if key not in seen:
            order.append(key)
            # first block gets 0, so the primary uniform (XeSystemConstants)
            # lands on binding 0 — the configuration verified on hardware.
            seen[key] = len(order) - 1
        new = seen[key]
        if new == old:
            return m.group(0)
        return m.group(0).replace('binding = %d' % old, 'binding = %d' % new, 1)

    return BLOCK_HEADER.sub(repl, text)


def transform_one(text: str) -> str:
    # 1. Drop `#extension GL_EXT_* : require` lines.
    text = EXT_PATTERN.sub('', text)
    # 1b. Drop Vulkan-style `highp sampler` / `highp texture` standalone
    #     precision qualifiers — Switch deko3d GLSL ES 3.10 doesn't accept
    #     `highp sampler NAME;` (it expects `uniform highp sampler2D NAME;`
    #     with the qualifier on the variable). Also rename `texture*` to
    #     `sampler*` to match ES 3.10 syntax where the opaque types are
    #     always samplers from the shader's point of view.
    text = SAMPLER_DECL.sub(r'\1\2\3 \4;', text)
    text = TEXTURE_DECL.sub(r'\1\2sampler\3 \4;', text)
    # 1c. Strip `demote;` standalone statements (Switch doesn't support the
    #     helper-invocation extension).
    text = DEMOTE_STMT.sub('', text)
    # 2. Drop the `#if defined(GL_EXT_control_flow_attributes)` block.
    text = EXT_IFBLOCK.sub('', text)
    # 3. Inject empty SPIRV_CROSS_* macro overrides + gl_VertexIndex alias
    #    after #version so UAM doesn't try to parse `[[dont_flatten]]` etc.,
    #    and GLSL ES 3.10 (which lacks gl_VertexIndex) can compile the VS
    #    shaders that reference it. gl_VertexIndex was added in GLSL 3.30 ES;
    #    it has the same semantics as gl_VertexID in ES 3.10.
    #
    #    IDEMPOTENCE: this postproc has been run over the same tree more than
    #    once, and re-injecting on an already-patched file stacked the macro
    #    block up to five times deep in every shader. Strip any previously
    #    injected block first, then inject exactly one.
    INJECTED_BLOCK = re.compile(
        r'(?:#define\s+SPIRV_CROSS_[A-Z_]+[^\n]*\n)'
        r'(?:#define\s+gl_VertexIndex\s+gl_VertexID[^\n]*\n)+'
    )
    text = INJECTED_BLOCK.sub('', text)
    text = re.sub(
        r'(#version\s+\d+\s+es\s*\n)',
        r'\1#define SPIRV_CROSS_FLATTEN\n'
        r'#define SPIRV_CROSS_BRANCH\n'
        r'#define SPIRV_CROSS_UNROLL\n'
        r'#define SPIRV_CROSS_LOOP\n'
        r'#define gl_VertexIndex gl_VertexID\n',
        text,
        count=1,
    )
    # 4. UBO: drop `set = N` (UAM rejects it), keep binding + std140. Apply
    #    to every UBO block (spirv-cross may emit several per file).
    text = LAYOUT_HEADER.sub(
        lambda m: f'layout(binding = {m.group(2)}, std140) uniform {m.group(3)} {{',
        text
    )
    # Re-run the same substitution on the leftover `layout(set = N, binding
    # = N, std140) uniform NAME` form (spirv-cross emits some UBOs without
    # the `scalar` qualifier, e.g. for BoolLoopConstants / FetchConstants).
    text = re.sub(
        r'layout\(\s*set\s*=\s*\d+\s*,\s*binding\s*=\s*(\d+)\s*,\s*std140\s*\)\s*uniform\s+(\w+)\s*\{',
        lambda m: f'layout(binding = {m.group(1)}, std140) uniform {m.group(2)} {{',
        text
    )
    # 5. SSBO: rewrite to a Switch-friendly form. UAM requires `layout(binding = N)`
    #    on every uniform / buffer block, even if it doesn't accept `set = N`.
    #    Strip `set = N,` from SSBO headers, keep `binding = N, std430`.
    #
    #    IMPORTANT: keep the shader's OWN binding number. An earlier version of
    #    this script hardcoded `binding = 0` for every SSBO, which collided with
    #    a UBO that also sat at binding 0 (XeSystemConstants vs XeSharedMemory in
    #    the FH1 vertex shaders). Two resources at one binding number makes the
    #    resulting DKSH unusable at runtime — a uniform bound there kills the
    #    draw. See memory entry "Switch NRO 闪退 vs 能进".
    text = SSBO_HEADER_ANY.sub(r'layout(binding = \1, std430) readonly buffer \2 {', text)
    # 5b. Handle the bare `buffer NAME {` form (when the post-processor
    #     already ran once but the brace is on the same line). No binding number
    #     is available here, so leave it to be renumbered by fix_binding_collisions().
    text = SSBO_BARE.sub(r'buffer \1 {', text)
    # 5c. Strip `set = N,` from any remaining `layout(set = N, binding = N)`
    #     qualifier (covers sampler / texture / image declarations, where
    #     UAM rejects `set` but accepts `binding`).
    text = LAYOUT_RESOURCE.sub(r'layout(binding = \2)', text)
    # 6. Strip per-field `layout(offset = N)` qualifiers inside uniform blocks.
    text = LAYOUT_OFFSET.sub('', text)
    # 7. Declare the vertex position input that the SPIR-V interface omitted,
    #    and redirect gl_Position reads to it (writes stay gl_Position).
    text = fix_missing_position_input(text)
    # 8. Hand out distinct binding numbers so a UBO and an SSBO can never
    #    collide on the same slot.
    text = fix_binding_collisions(text)
    return text

def main(argv):
    if len(argv) != 2:
        print(f'usage: {argv[0]} <glsl_dir>', file=sys.stderr)
        return 2
    root = Path(argv[1])
    count_ok = 0
    for glsl in sorted(root.rglob('*.glsl')):
        original = glsl.read_text(encoding='utf-8', errors='replace')
        patched = transform_one(original)
        if patched != original:
            glsl.write_text(patched, encoding='utf-8', errors='replace')
            count_ok += 1
    print(f'patched {count_ok} files under {root}')

if __name__ == '__main__':
    sys.exit(main(sys.argv))