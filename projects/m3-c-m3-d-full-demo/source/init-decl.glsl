// init-decl.glsl - Fragment shader global-scope declarations
//
// Inserted by m3c_translate right after the #version line (global
// scope). Declares the varyings that the init-body.glsl statements
// will reference.
//
// Register layout used by the M3-C IR in BuildFullDemoIrFragment:
//   r[4] = vertex color (vColor) -- passed from vertex shader
//   r[1] = tint constant -- adds slight reddish bias
//   r[0] = r[4]                     (mov, IR body)
//   r[5] = r[0] * r[1]              (mul, IR body)
//   outColor = r[5]                 (final assignment, adapter)
//
// inColor is the GLSL input name; we rename r[4] = inColor here
// because M3-C's translator only generates references to r[4] (it
// doesn't know about named varyings).

layout(location = 0) in vec4 inColor;