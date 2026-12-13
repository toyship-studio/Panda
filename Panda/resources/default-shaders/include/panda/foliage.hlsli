// A crown as a volume of leaves: what of the sun reaches a leaf through the leaves of its own
// crown, and where the way of that light leaves the crown. The mesh of a crown (veg_crown) and
// its billboard (flora_billboard) light a tree by these functions, so a tree is the same thing
// in both: the side towards the sun is lit, the light fades through the crown, and what the
// leaves on the way pass on is the soft light of the far side — foliage has no black side.
//
// The volume is a ball in the space of the crown: (position − center) / radii, where the center
// and the radii are those of the box of the foliage — the box of the drawn mesh (meshBoxCenter,
// meshBoxHalf of panda/draw.hlsli) for a mesh, the crown box of the baked model for a billboard.
// The ball is round about the vertical (one radius for both horizontal axes), so a tree turned
// about its trunk keeps it. The leaves that take the light away fill its core (CROWN_CORE): the
// box of a crown is that of its farthest shoots, and the shoots that stand out are lit. A ray is
// a unit world direction divided by the radii: lengths along it are meters.
#ifndef PANDA_FOLIAGE_HLSLI
#define PANDA_FOLIAGE_HLSLI

// The foliage fills its box past the ball inscribed in it: a ball this many times larger holds
// the whole box (the square root of three), and a point on it is outside the crown for certain.
static const float CROWN_REACH = 1.75;
// How far past that ball (m) the shadows of the neighbors are read: clear of the leaves that
// stand out of the box in the wind, and of the plane a billboard casts its own shadow from.
static const float CROWN_MARGIN = 0.5;
// The leaves that take the light fill a ball this share of the crown's: the shoots that stand
// out of it are the lit shell of the crown, and its depth begins under them.
static const float CROWN_CORE = 0.65;
// The light the leaves pass on fades this much slower than the straight light.
static const float CROWN_SCATTER_REACH = 0.6;

// The radii (m) of the crown of a mesh for its vertex shader: x — the horizontal one, y — the
// vertical one. `boxHalf` — the half-size of the box of the mesh (meshBoxHalf, whose w says
// whether there is a box), the axes — where the axes of the mesh point in the world, their
// lengths its scale. A mesh without a box has no volume: zero.
float2 crownRadiiOf(float4 boxHalf, float3 axisX, float3 axisY, float3 axisZ) {
    return boxHalf.w * float2(max(boxHalf.x * length(axisX), boxHalf.z * length(axisZ)), boxHalf.y * length(axisY));
}

// The place of a world point in the space of the crown with this center and these radii; zero
// (the middle of the crown) without a volume.
float3 crownPlace(float3 worldPos, float3 center, float2 radii) {
    return radii.x > 0.0 && radii.y > 0.0 ? (worldPos - center) / float3(radii.x, radii.y, radii.x)
                                          : float3(0.0, 0.0, 0.0);
}

// The length (m) of a ray inside the core of the crown, from a point of the crown space. A point
// inside the core: from it to the surface of the core. A point outside: the stretch the ray
// spends inside, 0 when it passes by — a leaf of the shell on the side of the sun is lit in
// full, one on the far side has the whole core before it.
float crownChord(float3 place, float3 ray) {
    place /= CROWN_CORE;
    ray /= CROWN_CORE;
    const float a = dot(ray, ray);
    const float b = 2.0 * dot(place, ray);
    const float c = dot(place, place) - 1.0;
    const float disc = b * b - 4.0 * a * c;
    if (disc <= 0.0 || a <= 1.0e-8) { return 0.0; }
    const float root = sqrt(disc);
    const float enter = (-b - root) / (2.0 * a);
    const float leave = (-b + root) / (2.0 * a);
    return max(0.0, leave - max(enter, 0.0));
}

// How far (m) along the ray a point of the crown space leaves the crown for good: the surface of
// the ball CROWN_REACH times the crown's, and CROWN_MARGIN past it. A ray that is outside that
// ball already goes the margin alone.
float crownExit(float3 place, float3 ray) {
    const float3 scaledPlace = place / CROWN_REACH;
    const float3 scaledRay = ray / CROWN_REACH;
    const float a = dot(scaledRay, scaledRay);
    const float b = 2.0 * dot(scaledPlace, scaledRay);
    const float c = dot(scaledPlace, scaledPlace) - 1.0;
    const float disc = b * b - 4.0 * a * c;
    if (disc <= 0.0 || a <= 1.0e-8) { return CROWN_MARGIN; }
    return max((-b + sqrt(disc)) / (2.0 * a), 0.0) + CROWN_MARGIN;
}

// What of the sun reaches a leaf through `way` meters of its own crown. x — straight: the light
// that lights the face of the leaf. y — passed on by the leaves on the way, from leaf to leaf:
// it has no direction left and lights a leaf whichever way it is turned; none at the surface
// towards the sun, the most a little way in, and it reaches several times deeper than the
// straight light. `density` — how much of the light a meter of the crown takes (1/m).
float2 crownSun(float way, float density) {
    const float depth = density * way;
    const float direct = exp(-depth);
    return float2(direct, exp(-depth * CROWN_SCATTER_REACH) - direct);
}

// The same for a picture of the crown from one side — a billboard, which has no depth. The leaf a
// pixel of it shows is the first one the line of sight meets, and how deep in the crown that is, is
// a matter of chance: where the picture is solid it is at the face, where the sky shows through —
// anywhere down the line. The answer is the mean over that chance, taken at three depths of equal
// chance. `place` — where the line of sight enters the ball of the crown, `look` — its unit world
// direction into the crown divided by the radii, `span` — its length inside the ball (m),
// `covered` — the share of the picture around the pixel that is foliage.
float2 crownSunSeen(float3 place, float3 look, float span, float covered, float3 ray, float density) {
    const float met = clamp(covered, 0.02, 0.98);
    const float rate = -log(1.0 - met) / max(span, 0.01);
    float2 sum = float2(0.0, 0.0);
    for (int i = 0; i < 3; ++i) {
        const float depth = -log(1.0 - met * ((float)i + 0.5) / 3.0) / rate;
        sum += crownSun(crownChord(place + look * depth, ray), density);
    }
    return sum / 3.0;
}

// How the light that leaves pass on spreads by the angle between the look and the sun: evenly,
// with a lobe forward — a crown glows towards an eye that looks at the sun through it.
// `viewDirection` — from the leaf to the eye, `lightDirection` — from the leaf to the sun.
float crownPhase(float3 viewDirection, float3 lightDirection) {
    const float g = 0.6;
    const float cosine = dot(-viewDirection, lightDirection);
    const float lobe = (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * cosine, 1.0e-3), 1.5);
    return lerp(1.0, lobe, 0.33);
}

#endif
