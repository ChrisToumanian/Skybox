#include "plants.hpp"
#include <array>
#include <charconv>

namespace skybox::plants {
namespace {
struct P {
    double x, y;
    P operator+(P b) const { return {x + b.x, y + b.y}; }
    P operator-(P b) const { return {x - b.x, y - b.y}; }
    P operator*(double t) const { return {x * t, y * t}; }
};

// A small coverage and pigment map. The two channels are premultiplied
// together so distant leaves retain their colour when the GPU filters them.
struct Painter {
    std::vector<uint8_t> map = std::vector<uint8_t>(textureSize * textureSize * 2);
    int tile = 0;
    uint32_t id = 571;
    double rand() { return hash32(id += 1127u) / 4294967296.; }
    void stroke(P a, P b, double start, double end, double tint) {
        P d = b - a;
        double inv = 1. / std::max(.0001, d.x * d.x + d.y * d.y);
        double r = std::max(start, end) + 1;
        int left = std::max(3, int(std::min(a.x, b.x) - r)),
            right = std::min(252, int(std::max(a.x, b.x) + r));
        int low = std::max(3, int(std::min(a.y, b.y) - r)),
            top = std::min(508, int(std::max(a.y, b.y) + r));
        for (int y = low; y <= top; y++) {
            for (int x = left; x <= right; x++) {
                P p = {x - a.x, y - a.y};
                double t = std::clamp((p.x * d.x + p.y * d.y) * inv, 0., 1.);
                P e = p - d * t;
                double width = mix(start, end, t);
                double ds = e.x * e.x + e.y * e.y;
                if (ds > (width + .5) * (width + .5))
                    continue;
                double cover = std::min(1., width + .5 - sqrt(ds));
                int k = 2 * ((y + 512 * (tile / 4)) * textureSize + x + 256 * (tile % 4));
                map[k] = uint8_t(mix(map[k], 255., cover));
                map[k + 1] = uint8_t(mix(map[k + 1], std::clamp(tint, 0., 1.) * 255, cover));
            }
        }
    }
    void leaf(P a, P b, double width, double tint) {
        // Paint in the leaflet's own frame. A curving rib, warm edge
        // and contrasting half tones keep their shape in the mip chain.
        P axis=b-a;
        double length=sqrt(axis.x*axis.x+axis.y*axis.y);
        if(length<1.) return;
        axis=axis*(1./length);
        P across{-axis.y,axis.x};
        double bend=.32*sin(a.x*.28+b.y*.12);
        int margin=int(ceil(width*1.39))+1;
        int left=std::max(3,int(std::min(a.x,b.x))-margin);
        int right=std::min(252,int(std::max(a.x,b.x))+margin);
        int bottom=std::max(3,int(std::min(a.y,b.y))-margin);
        int top=std::min(508,int(std::max(a.y,b.y))+margin);
        for (int y=bottom;y<=top;++y) for(int x=left;x<=right;++x) {
            P p{x-a.x,y-a.y};
            double t=(p.x*axis.x+p.y*axis.y)/length;
            if(t<=0. || t>=1.) continue;
            double profile=4.*t*(1.-t);
            double u=(p.x*across.x+p.y*across.y)-width*bend*profile;
            // Serrations on the long pinnae and a finer broken edge on
            // broad leaves. The rib stays continuous down to the stem.
            double teeth = tile==Fern-10 ? .114 : .051;
            double edge=width*profile*(1.13-.31*t+teeth*sin(53.*t+.37*u+1.3*profile))-fabs(u);
            double alpha=std::clamp(edge+.52,0.,1.);
            if(alpha<=0.) continue;
            double rib=1.-smooth(.05,1.17-.64*t,fabs(u));
            double vein=0.;
            if (width>5.) {
                // Offset the veins across the rib. They curve towards the
                // apex before tapering out just short of the leaf margin.
                double spread=fabs(u)/width;
                double phase=6.*t-spread*(.87+.68*spread)+(u<0.?.32:0.);
                double branch=fabs(phase-floor(phase+.5));
                vein=(.19*(1.-smooth(.015,.162,branch))-.042)
                     *smooth(.5,2.,edge)*(1.-.51*spread);
            }
            double light=tint*(.625+.574*t+.146*std::clamp(u,-1.,1.)+vein)
                         +.218*rib+.154*(1.-smooth(.16,1.55,edge));
            int k=2*((y+512*(tile/4))*textureSize+x+256*(tile%4));
            map[k]=uint8_t(mix(map[k],255.,alpha));
            map[k+1]=uint8_t(mix(map[k+1],255.*std::clamp(light,0.,1.),alpha));
        }
    }
    void needles(P a, P b, double size, double tint) {
        P dir = b - a;
        double len = sqrt(dir.x * dir.x + dir.y * dir.y);
        auto axis = dir * (1. / std::max(.001, len));
        P side = {-axis.y, axis.x};
        stroke(a, b, 2.1, .56, tint * .59);
        for (double i = 1; i < len; i += 1.88 + rand() * 2.05) {
            auto stem = a + axis * i;
            for (int sign : {-1, 1}) {
                double l = size * (.64 + rand() * .61) * (1. - .43 * i / len);
                P tip = stem + (axis * (.48 + rand() * .76) + side * (sign * (.42 + rand() * .61))) * l;
                double light=tint*(.71+rand()*.48);
                P joint=stem+(tip-stem)*.61+axis*(l*.092);
                // The darker heel anchors each needle into the twig.
                stroke(stem,joint,1.49,.95,light*.73);
                stroke(joint,tip,.95,.24,light*1.16);
                stroke(stem+side*(sign*.66),joint+side*(sign*.38),.46,.26,light*1.33);
            }
        }
    }
    void evergreen(bool open) {
        P root{128, 4}, top{127, 472};
        stroke(root, top, 4., 1., .34);
        for (int i = 0; i < 24; i++) {
            double t = (i + rand() * .78) / 25.;
            int sign = i % 2 ? 1 : -1;
            P from = root + (top - root) * t;
            double len = (.63 + .37 * rand()) * (.98 - .65 * t);
            P end = from + P{sign * (open ? 117. : 99.), 96. + 56. * rand()} * len;
            double shade = .45 + .32 * t + .115 * rand();
            for (int j = 0; j < (open ? 3 : 5); j++) {
                double u = j / (open ? 3. : 5.);
                P p = from + (end - from) * u;
                P q = p + P{sign * (j % 2 ? 32. : -14.), 38. + 26. * rand()} * (len * (1. - .42 * u));
                needles(p, q, open ? 10. : 13., shade * (.93 + .29 * rand()));
            }
            needles(from, end, 13., shade);
        }
        needles(root + P{0, 21}, top + P{1, 17}, 20., .67);
    }
    void palm() {
        for (int sign : {-1, 1}) {
            for (int j = 0; j < 37; ++j) {
                double t = .045 + j * .0244 + rand() * .014;
                double l = (.73 + rand() * .27) * pow(sin(t * 3.14), .57);
                P a = {128., t * 491}, d = {sign * 118. * l, (72. + 102. * t) * l};
                double shade = .49 + .38 * rand();
                P b = a + P{d.x * .48, d.y * .645};
                double w = 2.03 + rand() * 1.61;
                stroke(a, b, 3.8, w, shade * .9);
                P curl=b+(a+d-b)*.58+P{1.8*sign,1.9};
                stroke(b,curl,w,w*.62,shade);
                stroke(curl,a+d,w*.62,.23,shade*1.15);
                stroke(a + P{0., 2}, b + P{0., 2}, .72, .56, shade + .13);
                stroke(b+P{0.,2.},curl+P{0.,1.},.56,.27,shade+.21);
                if(j%5==1) {
                    // A split near the tip of the older palm leaflets.
                    stroke(curl,a+d+P{sign*3.3,-6.5},w*.38,.16,shade*.79);
                }
            }
        }
        stroke({128, 0}, {128, 498}, 5, .83, .8);
    }
    void clump(bool fine, bool heads) {
        int count = heads ? 7 : (fine ? 33 : 23);
        for (int i = 0; i < count; i++) {
            double side = rand() * 2 - 1;
            double l = (.36 + .63 * rand()) * (1. - .21 * fabs(side));
            P start = {128 + side * (heads ? 86. : 79.) + rand() * 15., 3};
            double reach = (rand() - .47) * 55 + side * 29;
            double droop=heads ? .06 : .19+.49*side*side;
            P old = start;
            double shade = .42 + rand() * .36;
            double width = heads ? 2.5 : (fine ? 1.83 : 2.59) * (.77 + .72 * rand());
            // An occasional folded tip and half-lit blade break the fan's
            // silhouette. Do not consume random draws used by other tiles.
            double fold=heads ? 0. : smooth(.54,.92,hash32(id^0x59c4d623u)/4294967296.);
            // Carry both margins across joints. The bright edge follows the
            // blade as it twists, rolling into shadow on bent tips.
            double previousWidth=width*(heads ? .8 : 1.17);
            double roll=heads ? 0. : hash32(id^0x918fafe3u)/4294967296.;
            P rim{previousWidth*.61,0.};
            for (int k = 1; k <= 8; k++) {
                double t = k * .125;
                P end = start + P{reach*t*(.48+.52*t)+side*droop*21.*t*t,
                                  (heads ? 392. : 493.)*l*t*(1.12-.12*t-droop*t*t*.35)};
                double heel=fold*std::max(0.,t-.72);
                end=end+P{side*57.,-345.*l}*heel;
                double w=width*(heads ? .8 : 1.17-1.11*t);
                double light=shade*(.46+t*.77)+fold*.065*t-heel*.53;
                stroke(old,end,previousWidth,w,light);
                P nextRim{w*(.61-.99*roll*t-.24*fold*t),0.};
                stroke(old+rim,end+nextRim,.25*previousWidth,.25*w,light+.19-heel*.54);
                rim=nextRim;
                previousWidth=w;
                old = end;
            }
            if (heads) {
                for (int j = 0; j < 11; j++) {
                    P p = old + P{reach * .017, 5.5} * j;
                    P spike{(j % 2 ? 1. : -1.) * (4. + rand() * 6) + reach * .042, 15. + rand() * 8};
                    leaf(p,p+spike,2.45,.72+.011*j+rand()*.11);
                    stroke(p+spike,p+spike*1.52,.67,.19,.97);
                }
            }
        }
    }
    void twigs(bool fern) {
        // Draw the paired leaves from points on the same bowed rachis.
        // Leave a short length of bare stem at the base, then build up to
        // the widest part before tapering to a single terminal leaflet.
        auto rib = [fern](double t) {
            double x = (fern ? 13. : -21.) * t * (1.-t) + 7.*t*t*sin(5.6*t);
            return P{128.+x, 3.+466.*t};
        };
        for (int i=0;i<16;i++) {
            double t=i/16.;
            P a=rib(t), b=rib(t+1./16.);
            stroke(a,b,4.1-3.*t,3.95-3.*t,.41+.22*t);
            stroke(a+P{1.,0.},b+P{1.,0.},1.2-.76*t,1.13-.76*t,.78);
        }
        for (int sign : {-1, 1}) {
            int count = fern ? 24 : 9;
            for (int j = 0; j < count; j++) {
                double t = (fern ? .16 : .065) + (fern ? .83 : .857) * (j + .48 * rand() + .22 * sign) / count;
                P a = rib(t);
                double l = (.77 + .23 * rand()) * (1. - t * t);
                if (fern) {
                    l *= .46+.54*smooth(.145,.36,t);
                    P b = a + P{sign * 129., 15.+123.*t+21.*rand()} * l;
                    leaf(a, b, 10.3 * l + 1.8, .43 + .26 * rand() + .19 * t);
                } else {
                    // Fill the end of each twig with a fan of overlapping leaf pairs.
                    double spread = .89 + .105 * rand();
                    P b = a + P{sign * 85. * spread, 90.} * sqrt(l);
                    stroke(a, b, 2.7, .72, .38);
                    for (int i = 0; i < 9; i++) {
                        P c = a + (b - a) * ((i + rand() * .71) * .114);
                        double angle = (i % 2 ? .32 : 1.51) + rand() * .79;
                        P end = c + P{sign * cos(angle), sin(angle)} * (27. + rand() * 25.);
                        leaf(c, end, 6.7 + rand() * 6., .29 + .42 * rand() + .14 * t + .013 * i);
                    }
                }
            }
        }
        leaf(rib(.96),{126.,503.},fern ? 5.7 : 11.3,.75);
    }
};
} // namespace
static std::vector<uint8_t> makeAtlas() {
    Painter p;
    p.tile = Spruce - 10;
    p.evergreen(false);
    p.tile = Fir - 10;
    p.evergreen(true);
    p.tile = Frond - 10;
    p.palm();
    p.tile = Meadow - 10;
    p.clump(false, false);
    p.tile = Brush - 10;
    p.twigs(false);
    p.tile = Fern - 10;
    p.twigs(true);
    p.tile = Oats - 10;
    p.clump(true, true);
    p.tile = Sedge - 10;
    p.clump(true, false);
    return std::move(p.map);
}
const std::vector<uint8_t>& foliageAtlas() {
    static const auto atlas = makeAtlas();
    return atlas;
}
namespace {
// Orthographically project a representative 3D specimen once, at two
// samples per axis. Keep its real branch gaps, cutouts and visible surface
// depth for self-shade. The resulting RG8 card needs just one texture read
// in both colour and depth passes, including when viewed through a lens.
void projectTree(Mesh& tree,uint8_t* out,int stride,const uint8_t* pack=nullptr) {
    constexpr int size=2*cardSize;
    struct Surface { float depth=-2.f, light=0.f; };
    std::vector<Surface> surface(size*size);
    // Centre the root and remove the specimen's overall lean. Individual
    // trees reapply their own seeded lean and width when placing the quad.
    double height=.001,left=0.,right=0.;
    for(const auto& v:tree.vertices) {
        height=std::max(height,double(v.pos.y));
        left=std::min(left,double(v.pos.x));
        right=std::max(right,double(v.pos.x));
    }
    double lean=(left+right)*.5/height, radius=.001;
    for(const auto& v:tree.vertices)
        radius=std::max(radius,fabs(v.pos.x-v.pos.y*lean));
    for(auto& v:tree.vertices) {
        const auto p=v.pos;
        v.pos={size*(.5+.49*(p.x-p.y*lean)/radius)-.5,
               size*(p.y/height+.1)/1.1-.5,p.z/height};
    }
    const auto& leaves=foliageAtlas();
    for(size_t i=0;i<tree.indices.size();i+=3) {
        const auto& a=tree.vertices[tree.indices[i]];
        const auto& b=tree.vertices[tree.indices[i+1]];
        const auto& c=tree.vertices[tree.indices[i+2]];
        const Vec ab=Vec(b.pos)-a.pos, ac=Vec(c.pos)-a.pos;
        double det=ab.x*ac.y-ab.y*ac.x;
        if(fabs(det)<1.e-7) continue;
        double scale=1./det;
        int x0=std::max(0,int(ceil(std::min({a.pos.x,b.pos.x,c.pos.x}))));
        int x1=std::min(size-1,int(std::max({a.pos.x,b.pos.x,c.pos.x})));
        int y0=std::max(0,int(ceil(std::min({a.pos.y,b.pos.y,c.pos.y}))));
        int y1=std::min(size-1,int(std::max({a.pos.y,b.pos.y,c.pos.y})));
        int kind=int(a.material.x);
        bool bark=kind==Bark || kind==PalmTrunk || kind>=SmoothBark;
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            double u=((x-a.pos.x)*ac.y-(y-a.pos.y)*ac.x)*scale;
            double v=(ab.x*(y-a.pos.y)-ab.y*(x-a.pos.x))*scale;
            double w=1.-u-v;
            if(u<0. || v<0. || w<0.) continue;
            auto& hit=surface[y*size+x];
            double depth=a.pos.z+ab.z*u+ac.z*v;
            if(depth<=hit.depth) continue;
            double pigment=.55;
            if(kind<Blade || kind==Spray) {
                const auto st=Vec(a.uv)*w+Vec(b.uv)*u+Vec(c.uv)*v;
                int tile=kind==Spray ? Brush-Spruce : kind-Spruce;
                auto texel=[](double t,int n){return std::clamp(int(t*n),0,n-1);};
                const auto* sample=pack
                    ? pack+2*(texel(st.y,cardSize)*stride+texel(st.x,cardSize))
                    : leaves.data()+2*((512*(tile/4)+texel(st.y,512))*textureSize+
                                       256*(tile%4)+texel(st.x,256));
                if(sample[0]<(kind==Frond ? 110 : 83)) continue;
                pigment=double(sample[1])/sample[0];
            }
            double facing=a.normal.y*w+b.normal.y*u+c.normal.y*v;
            double exposure=.27+.46*pigment+.16*facing+.16*y/size;
            hit={float(depth),bark ? .055f : float(exposure)};
        }
    }
    // A fork directly over a spray blocks more sky than a gap between
    // boughs. Store this local shade independent of the moving sun.
    for(int y=0;y<cardSize;++y) for(int x=0;x<cardSize;++x) {
        int count=0;
        double sum=0.;
        for(int j=2*y;j<=2*y+1;++j) for(int i=2*x;i<=2*x+1;++i) {
            const auto& hit=surface[j*size+i];
            if(hit.light<=0.) continue;
            ++count;
            int shade=0;
            if(j+9<size) for(int dx:{-7,0,7})
                if(i+dx>=0 && i+dx<size && surface[(j+9)*size+i+dx].depth>hit.depth+.013f)
                    ++shade;
            sum+=hit.light<.1 ? hit.light : std::clamp(hit.light-.082*shade,.2,.98);
        }
        int k=2*(y*stride+x);
        out[k]=uint8_t(255.*count/4.+.5);
        out[k+1]=uint8_t(255.*sum/4.+.5);
    }
}

int cardOffset(int slot,int stride) {
    int left=cardCell*(slot%cardColumns)+cardGutter;
    int bottom=cardCell*(slot/cardColumns)+cardGutter;
    return 2*(bottom*stride+left);
}
} // namespace
std::vector<uint8_t> crownAtlas() {
    std::vector<uint8_t> pixels(textureSize*textureSize*2);
    Mesh tree;
    for(int slot=0;slot<alpineCrowns+alpineVariants;++slot) {
        tree.vertices.clear();
        tree.indices.clear();
        auto form=slot>=alpineCrowns ? TreeForm::Conifer : TreeForm(slot/2);
        growTree(tree,{},10.,hash32(5731u+slot),19.,form,0.);
        projectTree(tree,pixels.data()+cardOffset(slot,textureSize),textureSize);
    }
    return pixels;
}
namespace {
// The pack describes the overall branching habit. Reconstruct the edge,
// sprays and gaps once at upload time, never in a screen-space noise pass.
struct Card {
    std::array<uint32_t,32> rows{};
    TreeForm form;
    explicit Card(const FoliageRule& r) : form(treeFromPack(r.species)) {
        for (int y=0;y<32;++y) {
            const char* row=r.silhouette.data()+(31-y)*8;
            if (std::from_chars(row,row+8,rows[y],16).ptr!=row+8) rows[y]=0;
        }
    }
    bool bit(int x,int y) const {
        return unsigned(x)<32 && unsigned(y)<32 && (rows[y]&(0x80000000u>>x));
    }
    // Values are coverage and pigment. Pigment is premultiplied when stored.
    P sample(int i,int j) const {
        constexpr int scale=cardSize/32;
        const int col=i/scale,row=j/scale;
        if (form==TreeForm::Empty)
            return {double(bit(col,row)),(98.+3.*row+(hash32(row*32+col)&31))/255.};
        double x=(i+.5)/scale-.5, y=(j+.5)/scale-.5;
        int u=int(floor(x)),v=int(floor(y));
        double density=mix(mix(bit(u,v),bit(u+1,v),x-u),
                           mix(bit(u,v+1),bit(u+1,v+1),x-u),y-v);
        if (!density) return {};
        // Climate species include the whole trunk and forks. Protect these
        // thin connections from perforation below the actual leaf line.
        constexpr double fork[]={8.,10.,14.,20.,19.,14.,17.};
        static_assert(std::size(fork)==int(TreeForm::Empty)-int(TreeForm::BlackSpruce));
        double bare=form>=TreeForm::BlackSpruce ? fork[int(form)-int(TreeForm::BlackSpruce)] : 0.;
        double crown=bare ? smooth(bare-1.,bare+2.,y) : 1.;
        double spread=fabs(x-15.5);
        bool needle=form==TreeForm::Conifer || form==TreeForm::WeepingCedar ||
                    form==TreeForm::ScotsPine || form==TreeForm::Larch || form==TreeForm::BlackSpruce;
        bool umbrella=form==TreeForm::Acacia || form==TreeForm::UmbrellaThorn;
        uint32_t seed=hash32(unsigned(form)+719u);
        // Broad clumps spread across the umbrella. Evergreen boughs slope
        // out from a continuous leader, with narrower gaps between shelves.
        double level=needle ? y+.46*spread : y;
        double pad=noise({x*.43,level*(needle ? 1.08 : umbrella ? .79 : .47),0},seed);
        double spray=noise({x*1.33+pad,y*1.65,0},seed+19);
        double leaf=hash32(seed+unsigned(j*cardSize+i))/2147483648.-1.;
        double fringe=.66*pad+.42*spray+.19*leaf;
        if (needle) fringe*=.18+.82*smooth(.6,3.5,spread);
        double cover=smooth(.32,.63,density+crown*fringe-(1.-crown)*.085);
        double open=3.-bit(col-1,row+1)-bit(col,row+1)-bit(col+1,row+1);
        double tint=81.+y*1.35+spread*1.82+13.*open+49.*pad+32.*spray+15.*leaf;
        return {cover,mix(.046,std::clamp(tint/255.,.2,.98),crown)};
    }
};
} // namespace
bool cardHit(const FoliageRule& r,double u,double v) {
    if (!hasCard(r)) return false;
    auto texel=[](double t) { return std::clamp(int(t*cardSize),0,cardSize-1); };
    double threshold=r.card==Frond-Spruce ? .43 : r.card==Oats-Spruce ? .195 : .349;
    return int(Card(r).sample(texel(u),texel(v)).x*255.+.5)>=threshold*255.;
}
std::vector<uint8_t> packAtlas(const std::vector<FoliageRule>& rules,bool includeCrowns) {
    int rows=0;
    for (const auto& r:rules)
        if (hasCard(r)) rows=std::max(rows,1+r.layer/cardColumns);
    int stride=includeCrowns ? atlasWidth : textureSize;
    std::vector<uint8_t> pixels(rows*cardCell*stride*2);
    for (const auto& r:rules) {
        if (!hasCard(r)) continue;
        const Card card(r);
        auto* mask=pixels.data()+cardOffset(r.layer,stride);
        for (int y=0;y<cardSize;++y) for (int x=0;x<cardSize;++x) {
            auto sample=card.sample(x,y);
            int k=2*(y*stride+x);
            mask[k]=uint8_t(255.*sample.x+.5);
            mask[k+1]=uint8_t(mask[k]*sample.y+.5);
        }
        if(!includeCrowns || card.form==TreeForm::Empty) continue;
        auto* projected=mask+2*textureSize;
        if(card.form>=TreeForm::BlackSpruce) {
            // Climate packs already include the stem and stilt roots.
            for(int y=0;y<cardSize;++y)
                std::copy_n(mask+2*y*stride,2*cardSize,projected+2*y*stride);
        } else {
            // Older packs describe one frond, bough or cluster of leaves.
            // Render those same authored masks on the crossed-card tree.
            Mesh tree;
            treeCards(tree,{},10.,hash32(741u+r.species),card.form,0.,r.card);
            // A horizontal fan looks edge-on from ground level. A slightly
            // elevated view separates the radiating fronds from the hub.
            if(card.form==TreeForm::Coconut || card.form==TreeForm::FanPalm ||
               card.form==TreeForm::Pandanus || card.form==TreeForm::Joshua)
                for(auto& v:tree.vertices) v.pos.y-=.57f*v.pos.z;
            projectTree(tree,projected,stride,mask);
        }
    }
    return pixels;
}
} // namespace skybox::plants
