// init.glsl - Fragment shader register init block
//
// Inserted by m3c_translate at the start of main() (before the M3-C
// IR body). Loads registers from inputs so the IR body has data to
// operate on.
//
// Register layout used by the M3-C IR in BuildFullDemoIrFragment:
//   r[4] = vertex color (vColor) -- passed from vertex shader
//   r[1] = tint constant -- adds slight reddish bias
//   r[0] = r[4]                     (mov, IR body)
//   r[5] = r[0] * r[1]              (mul, IR body)
//   outColor = r[5]                 (final assignment, adapter)
//
// Note: inColor is the GLSL input name; we rename r[4] = inColor here
// because M3-C's translator only generates references to r[4] (it
// doesn't know about named varyings).

layout(location = 0) in vec4 inColor;
r[1] = vec4(1.05, 0.85, 1.0, 1.0);
r[4] = inColor;