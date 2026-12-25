#include "textures.hpp"
#include "world.hpp"
namespace skybox::textures {
namespace {
constexpr int pixels = size * size;
using Field = std::vector<float>;

int at(int x, int y) {
    return (y & (size - 1)) * size + (x & (size - 1));
}
uint8_t byte(float value) {
    return uint8_t(std::clamp(value, 0.f, 1.f) * 255.f + .5f);
}
struct Random {
    uint32_t state;
    float next() { return (hash32(state++) >> 8) * (1.f / 16777216.f); }
};
float fade(float x) {
    return x * x * (3 - 2 * x);
}

// Wrap the coarse lattice before interpolation. Every octave tiles exactly.
void octave(Field& field, int count, float weight, Random& rng) {
    Field grid(count * count);
    for (auto& n : grid)
        n = rng.next() - .5f;
    float scale = float(count) / size;
    for (int y = 0; y < size; y++) {
        float v = y * scale;
        int row = int(v) * count, next = (int(v) + 1) % count * count;
        float dy = fade(v - int(v));
        for (int x = 0; x < size; x++) {
            float u = x * scale;
            int i = int(u), j = (i + 1) % count;
            float a = grid[row + i] * (1 - dy) + grid[next + i] * dy;
            float b = grid[row + j] * (1 - dy) + grid[next + j] * dy;
            field[y * size + x] += weight * (a + (b - a) * fade(u - i));
        }
    }
}

// Build overlapping domes with different diameters. Use their upper
// envelope to keep the rounded lobes when several of them merge.
void billows(Field& field, int count, float weight, Random& rng) {
    Field lobes(pixels);
    float step = float(size) / count;
    for (int j = 0; j < count; j++)
        for (int i = 0; i < count; i++) {
            float cx = (i + rng.next()) * step, cy = (j + rng.next()) * step;
            float radius = step * (.47f + .49f * rng.next());
            float height = .66f + .34f * rng.next();
            for (int y = int(cy - radius); y <= cy + radius; ++y) {
                for (int x = int(cx - radius); x <= cx + radius; ++x) {
                    float a = (x - cx) / radius, b = (y - cy) / radius;
                    auto& l = lobes[at(x, y)];
                    l = std::max(l, height * (1 - a * a - b * b));
                }
            }
        }
    for (int i = 0; i < pixels; ++i)
        field[i] += weight * (lobes[i] - .55f);
}
} // namespace

std::vector<uint8_t> clouds() {
    Random rng{7949};
    Field height(pixels, .5f), detail(pixels, .5f);
    octave(height, 7, .76f, rng);
    octave(height, 14, .31f, rng);
    billows(height, 14, .26f, rng);
    billows(height, 33, .135f, rng);
    octave(height, 58, .066f, rng);
    billows(detail, 28, .55f, rng);
    billows(detail, 66, .26f, rng);
    octave(detail, 96, .24f, rng);
    octave(detail, 182, .135f, rng);
    std::vector<uint8_t> result(pixels * 2);
    for (int i = 0; i < pixels; ++i) {
        result[i * 2] = byte(height[i]);
        result[i * 2 + 1] = byte(detail[i]);
    }
    return result;
}

std::vector<uint8_t> ground() {
    Random rng{139369};
    Field grit(pixels), height(pixels), tone(pixels, .5f);
    octave(height, 11, .84f, rng);
    octave(height, 35, .39f, rng);
    octave(height, 81, .21f, rng);
    octave(height, 145, .08f, rng);
    for (int i = 0; i < pixels; ++i) {
        float grain = rng.next() - .5f;
        tone[i] += .55f * height[i] + .085f * grain;
        height[i] += .028f * grain;
    }
    // Scatter small clusters of flattened chips rather than a uniform
    // speckle. Heights include a shallow pocket around the edge of each chip.
    for (int i = 0; i < 422; ++i) {
        float x0 = rng.next() * size, y0 = rng.next() * size;
        for (int j = 0; j < 9; ++j) {
            float cx = x0 + (rng.next() - .5f) * 31, cy = y0 + (rng.next() - .5f) * 31;
            float a = rng.next() * 6.283185f, u = cosf(a), v = sinf(a);
            float r = 1.42f + rng.next() * (j == 0 ? 5.2f : 1.85f), aspect = 1.09f + rng.next() * .73f;
            float color = rng.next() - .54f;
            for (int y = int(cy - r - 1); y <= cy + r + 1; ++y)
                for (int x = int(cx - r - 1); x <= cx + r + 1; ++x) {
                    float dx = x - cx, dy = y - cy;
                    float s = (u * dx + v * dy) / r, t = (u * dy - v * dx) * aspect / r;
                    float d = s * s + t * t;
                    if (d >= 1.44f)
                        continue;
                    int k = at(x, y);
                    float rock = fade(std::max(0.f, 1 - d));
                    float pocket = fade(std::max(0.f, 1 - 1.94f * fabsf(d - .91f)));
                    height[k] += r * (.122f * rock - .012f * pocket);
                    tone[k] += color * rock - .12f * pocket;
                    grit[k] = std::max(grit[k], rock);
                }
        }
    }
    auto filtered = [&](int x, int y) {
        return height[at(x, y)] * .5f + .125f * (height[at(x - 1, y)] + height[at(x + 1, y)] +
                                                 height[at(x, y - 1)] + height[at(x, y + 1)]);
    };
    std::vector<uint8_t> result(pixels * 4);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            int k = at(x, y);
            result[4 * k] = byte(.5f + filtered(x - 1, y) - filtered(x + 1, y));
            result[4 * k + 1] = byte(.5f + filtered(x, y - 1) - filtered(x, y + 1));
            result[4 * k + 2] = byte(tone[k]);
            result[4 * k + 3] = byte(grit[k]);
        }
    return result;
}
// Tileable rock relief in a cliff's tangent plane. Preserve sharp ridges
// but run channels down the face, so the relief doesn't trace a cell grid.
std::vector<uint8_t> strata() {
    Random rng{0x45a79u};
    Field lift(pixels), bedding(pixels), warp(pixels), crust(pixels);
    octave(warp, 6, 1.f, rng);
    octave(warp, 12, .42f, rng);
    octave(warp, 35, .16f, rng);
    octave(crust, 64, .40f, rng);
    octave(crust, 173, .24f, rng);
    // Offset each horizontal slice by the local dip of the beds and
    // fracture them along two sets of diagonal bedding planes.
    for (int frequency=4;frequency<=128;frequency*=2) {
        Field layer(pixels);
        octave(layer, frequency, 1.f, rng);
        float scale=5.3f/frequency;
        for (int y=0;y<size;y++) for (int x=0;x<size;x++) {
            int k=at(x,y);
            int u=2*x+y+int(24.f*warp[k]);
            int v=y+int(20.f*warp[at(y,x)]);
            // Integer shears wrap across both boundaries.
            float a=layer[at(u,v)], b=layer[at(y+x,2*y-x)];
            float ridge=.25f-std::abs(a+.20f*b);
            lift[k]+=scale*(ridge+.29f*b);
            bedding[k]+=std::sqrt(scale)*(.36f*ridge+.19f*b);
        }
    }
    // On each pass route water to the three cells below,
    // removing more of the soft stone where several flows converge.
    Field rain(pixels,1), next(pixels), channel(pixels);
    for(int pass=0;pass<18;pass++) {
        std::fill(next.begin(),next.end(),.18f);
        for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
            int k=at(x,y);
            int l=at(x-1,y-1), c=at(x,y-1), r=at(x+1,y-1);
            float a=std::max(.001f,.027f+lift[k]-lift[l]);
            float b=std::max(.002f,.052f+lift[k]-lift[c]);
            float d=std::max(.001f,.027f+lift[k]-lift[r]);
            float water=.82f*rain[k]/(a+b+d);
            next[l]+=water*a;
            next[c]+=water*b;
            next[r]+=water*d;
        }
        rain.swap(next);
        for(int k=0;k<pixels;k++){
            float worn=std::min(1.f,rain[k]*.21f);
            channel[k]+=worn/18.f;
            lift[k]-=worn*.0049f;
        }
    }
    std::vector<uint8_t> result(pixels*4);
    for(int y=0;y<size;y++) for(int x=0;x<size;x++) {
        int k=at(x,y);
        float dx=lift[at(x-1,y)]-lift[at(x+1,y)],dy=lift[at(x,y-1)]-lift[at(x,y+1)];
        result[4*k]=byte(.5f+dx*1.13f);
        result[4*k+1]=byte(.5f+dy*1.18f);
        result[4*k+2]=byte(.47f+.59f*bedding[k]+.24f*crust[k]+.12f*lift[k]-.15f*channel[k]);
        result[4*k+3]=byte(channel[k]);
    }
    return result;
}
} // namespace skybox::textures
