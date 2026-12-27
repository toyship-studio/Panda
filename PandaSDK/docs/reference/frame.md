# The frame

One pipeline, forward: a shader computes the final color of its pixel.

1. **Shadows** of the sun and of the lamps.
2. **The world**, in linear light that may exceed 1, and what glows next to it.
3. **The camera**: auto exposure, bloom, your effects, the tonemap, antialiasing.
4. **Ambient occlusion**, for the next frame.

## Units of light

- An intensity is what a white matte surface facing the light sends back. A sun of 1 lights it to 1; the sky
  is in the same unit.
- Set lights as strong as they are and bring the frame to the screen with `exposure`: nothing is cut
  before the tonemap.
- A physical shader multiplies an intensity by π before `shadeLight` and passes `albedo / PI`.

Effects of your own are a `.postfx`: a chain of passes over the frame, named by the camera. One that
does the tonemap itself says `handlesTonemap` and reads `tonemapParams`.
