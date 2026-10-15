// init-body.glsl - Fragment shader register init statements
//
// Inserted by m3c_translate at the start of main() (before the M3-C
// IR body). Loads registers from inputs so the IR body has data to
// operate on.

r[1] = vec4(1.05, 0.85, 1.0, 1.0);
r[4] = inColor;