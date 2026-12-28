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

// A two-metre tile of overlapping cushions. Store the relief separately
// from the litter so the same moss can climb a rock without stuck leaves.
std::vector<uint8_t> moss() {
    Random rng{79213};
    Field height(pixels,.54f), leaves(pixels);
    billows(height, 14, .41f, rng);
    billows(height, 39, .29f, rng);
    billows(height, 106, .18f, rng);
    octave(height, 7, .31f, rng);
    for (auto& h : height) h += .15f*(rng.next()-.5f);

    // Each little drift shares a prevailing direction. Pointed blades
    // have a curved midrib and a darker half folded away from the light.
    for (int group=0; group<34; ++group) {
        float cx=rng.next()*size, cy=rng.next()*size, wind=6.283185f*rng.next();
        for (int i=0; i<5; ++i) {
            int x0=int(cx+72*rng.next()), y0=int(cy+72*rng.next());
            float angle=wind+3.7f*rng.next(), a=cosf(angle), b=sinf(angle);
            float length=5+12*rng.next(), width=length*(.19f+.29f*rng.next());
            float tone=.49f+.46f*rng.next(), curl=.9f*rng.next()-.45f;
            int span=int(length)+1;
            for (int y=-span; y<=span; ++y) for (int x=-span; x<=span; ++x) {
                float t=(x*a+y*b)/length;
                float s=(y*a-x*b)/width+curl*(1-t*t);
                float edge=(1-t*t)*(1-.26f*t)-fabsf(s);
                if (edge<=0) continue;
                float fold=fabsf(s)<.09f ? 1.16f : s<0 ? .72f : 1.f;
                leaves[at(x0+x,y0+y)]=tone*fold*std::min(1.f,edge*width);
            }
        }
    }
    std::vector<uint8_t> result(4*pixels);
    for (int y=0; y<size; ++y) for (int x=0; x<size; ++x) {
        int k=at(x,y);
        result[4*k]   = byte(.5f+height[at(x-1,y)]-height[at(x+1,y)]);
        result[4*k+1] = byte(.5f+height[at(x,y-1)]-height[at(x,y+1)]);
        result[4*k+2] = byte(height[k]);
        result[4*k+3] = byte(leaves[k]);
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
    // Each little fan of scree follows one strike. Chip away three pairs
    // of faces, then tilt the top plane. Bake the narrow pocket round its
    // foot into the pigment too, so loose gravel still reads in shade.
    for (int i = 0; i < 346; ++i) {
        float x0 = rng.next() * size, y0 = rng.next() * size;
        float strike = rng.next() * 6.283185f;
        for (int j = 0; j < 9; ++j) {
            float cx = x0 + (rng.next() - .5f) * 31, cy = y0 + (rng.next() - .5f) * 31;
            float a = strike + (rng.next() - .5f) * 1.54f, u = cosf(a), v = sinf(a);
            float r = 1.35f + rng.next() * (j == 0 ? 5.35f : 1.78f), aspect = 1.12f + rng.next() * 1.34f;
            float color = rng.next() * .67f - .392f, cut = .81f + .37f * rng.next();
            float tilt = .34f * (rng.next() - .5f);
            float box = 1.9f * r;
            for (int y = int(cy - box); y <= cy + box; ++y)
                for (int x = int(cx - box); x <= cx + box; ++x) {
                    float dx = x - cx, dy = y - cy;
                    float s = (u * dx + v * dy) / r, t = (u * dy - v * dx) * aspect / r;
                    float d = std::max({fabsf(s - .27f * t), fabsf(.54f*s + .81f*t),
                                        fabsf(.36f*s - cut*t - .13f)});
                    if (d >= 1.32f)
                        continue;
                    int k = at(x, y);
                    float rock = std::clamp((1.f - d) * 2.5f, 0.f, 1.f);
                    float pocket = fade(std::max(0.f, 1.f - 3.1f * fabsf(d - 1.f)));
                    height[k] += r * ((.092f + .12f * tilt * s) * rock - .019f * pocket);
                    tone[k] += (color + tilt * s) * rock - .225f * pocket;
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
    // Vary the strike and period of each bed. Reusing integer shears on
    // every octave lined up ridges in both diagonals, visible as a lattice
    // even in the snow mask. Warp both coordinates continuously on a torus
    // so the height gradients don't pick up whole-texel steps either.
    auto sampleLayer=[](const Field& layer,float u,float v) {
        const int x=int(std::floor(u)),y=int(std::floor(v));
        float s=u-x,t=v-y;
        float a=layer[at(x,y)],b=layer[at(x,y+1)];
        return (a+(layer[at(x+1,y)]-a)*s)*(1-t)+(b+(layer[at(x+1,y+1)]-b)*s)*t;
    };
    struct Bed {int frequency,xx,xy,yx,yy;};
    constexpr Bed beds[]={{6,1,1,-1,1},{9,2,-1,1,1},{17,1,0,1,2},
                          {29,1,2,-1,1},{61,2,1,-1,1},{109,1,-1,1,1}};
    for (auto [frequency,xx,xy,yx,yy]:beds) {
        Field layer(pixels);
        octave(layer,frequency,1.f,rng);
        float scale=6.1f/frequency;
        for (int y=0;y<size;y++) for (int x=0;x<size;x++) {
            int k=at(x,y);
            float u=x+28.f*warp[k]+8.f*warp[at(x+87,y-114)];
            float v=y+22.f*warp[at(y,x)];
            float a=sampleLayer(layer,xx*u+xy*v,yx*u+yy*v);
            float b=sampleLayer(layer,u+89.f,v-u+71.f);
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
