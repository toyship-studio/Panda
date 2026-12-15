// The sky of a picture (sky_picture.frag.hlsl): the vertex of every sky (panda/sky.hlsli).
#include "panda/sky.hlsli"

SkyPixel main(SkyVertex input) {
    return skyVertex(input);
}
