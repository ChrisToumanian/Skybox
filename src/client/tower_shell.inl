// Keep the pack's authored crown, spires and rooftop machinery. Below it,
// extrude an empty room to the exact planes used by collision. Glazing is
// a separate depth-tested sheet, shared by every storey on the elevation.
void addTowerShell(Mesh& into,const Chart& chart,const Block& b,const Mesh& source) {
    const int slot=b.finish/2;
    const auto d=doorway(b);
    const Vec h=d.half;
    const double ceiling=towerCeiling(b), base=d.bottom(), lintel=base+d.height;
    const double salt=((b.id*2654435761u)>>16)/65536.;
    const auto& asset=assets[slot];
    const auto& name=asset.name;
    int wall=name=="Glass Plaza Tower" ? 47 : name=="Bronze Office Tower" ? 51 :
             name=="Brick Loft House" ? 49 : name=="Construction Tower" ? 46 :
             name=="Terrace Apartments" || name=="Courtyard Apartments" ? 52 :
             name=="Gilded Mansard Tower" ? 50 : 48;
    const bool modern=wall==47 || wall==51 || wall==46;
    const bool loft=wall==49;
    const bool copper=wall==50 || wall==51 || name=="Verdigris Spire";
    constexpr int iron=7, brass=11, limestone=1;
    const int trim=modern ? 45 : loft ? 3 : limestone;
    const int stone=modern ? 45 : loft ? 25 : 2;
    const int fascia=modern ? 7 : loft ? 33 : 8;
    const int metal=wall==47 || wall==46 ? 45 : brass;
    auto vertex=[&](Vec p,Vec normal,int finish,Vec uv) {
        into.vertices.push_back({chart.toLocal(b.center+b.axes.world(p)),
            chart.axes.local(b.axes.world(normal)),{4.6,double(finish),finish>=46?salt:0.},uv});
    };
    auto quad=[&](Vec a,Vec x,Vec y,Vec normal,int finish,Vec tex,Vec du,Vec dv) {
        if (dot(cross(x,y),normal)<0.) {
            std::swap(x,y);
            std::swap(du,dv);
        }
        uint32_t i=uint32_t(into.vertices.size());
        vertex(a,normal,finish,tex);
        vertex(a+x,normal,finish,tex+du);
        vertex(a+x+y,normal,finish,tex+du+dv);
        vertex(a+y,normal,finish,tex+dv);
        into.indices.insert(into.indices.end(),{i,i+1,i+2,i+2,i+3,i});
    };
    auto slab=[&](double y,double sign,int finish) {
        quad({-h.x,y,-h.z},{2*h.x,0,0},{0,0,2*h.z},{0,sign,0},finish,
             {},{2*h.x,0,0},{0,2*h.z,0});
    };
    slab(-h.y,-1,7);
    slab(base,1,45);
    slab(ceiling,-1,45);
    slab(ceiling+.009,1,33);
    // Match the grid in city.glsl. Distribute the rounding error over
    // all the floors and bays instead of clipping windows at the corners,
    // roof cornice and first-floor string course after a stretch.
    const double storey=wall==46 ? 4.33 : 3.35/(.878+.212*std::fmod(salt*2.74,1.));
    const double pitch=wall==46 ? 1. : wall==47 ? 1.47 : wall==51 ? 2.7 : 2.43;
    const double cell=wall==46 ? 1. : pitch/(.832+.258*salt);
    const double height=ceiling-base;
    const double floors=std::max(1.,std::min(std::floor(height/2.95),std::round(height/storey)));
    const double landing=base+height/floors;
    const double edge=d.width*.5;
    const double portal=std::min(h.x,1.24);

    // A solid profile built against the street face. Expose only returns
    // that can be seen. Nothing in this batch moves with the two leaves.
    constexpr int sides=1, ends=2, rear=4;
    auto bar=[&](double a,double c,double lo,double hi,double back,double front,int part,int visible) {
        if (c<=a || hi<=lo) return;
        Vec x{c-a,0,0},y{0,hi-lo,0},z{0,0,front-back};
        Vec p{a,lo,h.z+back},u=x,v{0,y.y,0},w{z.z,0,0};
        quad(p+z,x,y,{0,0,1},part,{},u,v);
        if (visible&rear) quad(p,x,y,{0,0,-1},part,{},u,v);
        if (visible&sides) {
            quad(p,z,y,{-1,0,0},part,{},w,v);
            quad(p+x,z,y,{1,0,0},part,{},w,v);
        }
        if (visible&ends) {
            quad(p,x,z,{0,-1,0},part,{},u,{0,z.z,0});
            quad(p+y,x,z,{0,1,0},part,{},u,{0,z.z,0});
        }
    };
    const double head=std::min(landing-.17,lintel+(modern ? .48 : .23));
    const double sill=base+(modern ? .23 : loft ? .47 : .56);
    const double transom=head-(modern ? .41 : .32);
    // Street glazing sits behind the masonry. Each lite ends at its real
    // frame, so the glass pass cannot tint a mullion or cross the entry.
    auto shop=[&](double a,double c) {
        const double run=c-a;
        const int bays=std::clamp(int(std::round(run/(modern ? 1.68 : 2.28))),1,16);
        const double span=run/bays, pier=modern ? .070 : loft ? .138 : .196;
        bar(a,c,base,sill-.104,-d.wall,0,stone,0);
        bar(a,c,sill-.104,sill-.072,-d.wall,.042,iron,ends|sides);
        bar(a,c,sill-.072,sill,-d.wall,.094,trim,ends|sides);
        bar(a,c,head,head+.070,-d.wall,.054,fascia,ends|sides);
        bar(a,c,head+.070,landing,-d.wall,0,stone,0);
        for (int i=0;i<=bays;++i) {
            const double x=a+span*i;
            bar(std::max(a,x-.5*pier),std::min(c,x+.5*pier),sill,head,
                -d.wall,modern ? .018 : .044,modern ? fascia : trim,sides|rear);
            if (i==bays) break;
            const double left=x+.5*pier,right=x+span-.5*pier,mid=x+.5*span;
            const double rail=loft ? .028 : .021;
            auto pane=[&](double x0,double x1,double y0,double y1) {
                quad({x0,y0,h.z-.085},{x1-x0,0,0},{0,y1-y0,0},{0,0,1},
                     0,{x0,y0-base,0},{x1-x0,0,0},{0,y1-y0,0});
            };
            pane(left,right,transom+.024,head);
            bar(left,right,transom-.024,transom+.024,-.111,-.027,
                copper ? brass : iron,ends|rear);
            if (modern) pane(left,right,sill,transom-.024);
            else {
                pane(left,mid-rail,sill,transom-.024);
                pane(mid+rail,right,sill,transom-.024);
                bar(mid-rail,mid+rail,sill,transom-.024,-.116,-.035,iron,sides|rear);
            }
        }
    };
    const bool storefront=h.x-portal>1.32;
    const double bay=storefront ? portal : h.x;
    if (storefront) {
        shop(-h.x+.19,-portal);
        shop(portal,h.x-.19);
        for (double s:{-1.,1.}) {
            const double x=s*(h.x-.095);
            bar(x-.095,x+.095,base,landing,-d.wall,0,trim,0);
        }
    }

    // A stepped stone or dark enamel surround with a shadow line, cap
    // and recessed centre. Keep the fluted jambs clear of the door arc.
    const double shoulder=std::min(landing-.14,lintel+.14);
    if (portal>=1.12 && shoulder>lintel+.04) {
        for (double s:{-1.,1.}) {
            const double x=s*.994;
            bar(x-.091,x+.091,-h.y,base+.255,0,.093,fascia,ends|sides);
            bar(x-.077,x+.077,base+.255,shoulder,0,.067,trim,sides);
            bar(x-.035,x+.035,base+.255,shoulder,.067,.081,fascia,sides);
            bar(x-.008,x+.008,base+.255,shoulder,.081,.088,metal,sides);
        }
        bar(-1.101,1.101,shoulder,shoulder+.039,0,.115,iron,sides|ends);
        bar(-1.118,1.118,shoulder+.039,shoulder+.096,0,.151,trim,sides|ends);
        bar(-1.118,1.118,shoulder+.096,shoulder+.114,0,.158,metal,sides|ends);
        const double frieze=landing-shoulder-.22;
        if (frieze>.22) {
            const double lo=shoulder+.132;
            // An inset grille on office buildings and a stepped deco
            // keystone over the masonry portals.
            if (modern || loft) {
                const double y=lo+frieze*.5;
                const double r=std::min(.147,frieze*.5);
                bar(-.907,.907,y-r,y+r,0,.055,iron,sides|ends);
                for (int i=-1;i<=1;++i) {
                    double center=y+i*r*.59;
                    bar(-.817,.817,center-.009,center+.009,.055,.069,loft ? 33 : metal,sides|ends);
                }
            } else {
                const double top=lo+frieze;
                for (int k=-2;k<=2;++k) {
                    const double x=.102*k, step=std::abs(k);
                    const double front=.126-.032*step;
                    const double foot=lo+frieze*(.06+.206*step);
                    bar(x-.051,x+.051,foot,top,0,front,fascia,ends|sides);
                    bar(x-.013,x+.013,foot,top,front,front+.011,metal,sides|ends);
                }
            }
        }
    }
    for (int side=0;side<4;side++) {
        const Vec out=side==0 ? Vec{0,0,1} : side==1 ? Vec{1,0,0} :
                       side==2 ? Vec{0,0,-1} : Vec{-1,0,0};
        const Vec right{out.z,0,-out.x};
        const double width=side%2?h.z:h.x, depth=side%2?h.x:h.z;
        auto face=[&](double a,double c,double lo,double hi,int part) {
            if (c<=a || hi<=lo) return;
            Vec origin=right*a+out*depth+Vec{0,lo,0};
            Vec dx=right*(c-a),dy{0,hi-lo,0};
            Vec uv{a,lo-base,0.};
            Vec du{c-a,0,0},dv{0,hi-lo,0};
            if (part==wall) {
                const double bays=part==46 ? 6. : std::max(1.,std::round((c-a)/cell));
                uv={part==46 ? 0. : -std::floor(bays*.5)*cell-pitch*.5,
                    side ? 0. : storey,-2.};
                du.x=bays*cell;
                dv.y=storey*(side ? floors : floors-1.);
            }
            quad(origin,dx,dy,out,part,uv,du,dv);
            if (part==wall) quad(origin-out*.008,dx,dy,out,0,{a,lo,-2.},{c-a,0,0},{0,hi-lo,0});
        };
        // Cut the front into jambs and header, retaining a continuous sill.
        face(-width,width,-h.y,base,trim);
        if (side==0) {
            face(-bay,-edge,base,lintel,stone);
            face(edge,bay,base,lintel,stone);
            face(-bay,bay,lintel,landing,stone);
            for (double sign:{-1.,1.})
                quad({sign*edge,base,h.z-d.wall},{0,0,d.wall},{0,d.height,0},
                     {-sign,0,0},trim,{},{d.wall,0,0},{0,d.height,0});
            quad({-edge,lintel,h.z-d.wall},{d.width,0,0},{0,0,d.wall},
                 {0,-1,0},trim,{},{d.width,0,0},{0,d.wall,0});
        }
        const double low=side ? base : landing;
        const double corner=std::min(width*.09,modern ? .081 : .134);
        face(-width+corner,width-corner,low,ceiling,wall);
        face(-width,-width+corner,low,ceiling,modern ? iron : trim);
        face(width-corner,width,low,ceiling,modern ? iron : trim);
        // Mitred bands wrap all four elevations. The underside, stepped
        // drip edge and top form a continuous profile with no hidden caps.
        auto band=[&](double y0,double r0,double y1,double r1,int material) {
            auto i=uint32_t(into.vertices.size());
            Vec n=unit(out*(y1-y0)+Vec{0,r0-r1,0});
            auto cornerPoint=[&](double s,double y,double r) {
                const double x=s*(width+r);
                vertex(right*x+out*(depth+r)+Vec{0,y,0},n,material,{x,y+r,0});
            };
            cornerPoint(-1.,y0,r0); cornerPoint(1.,y0,r0);
            cornerPoint(1.,y1,r1); cornerPoint(-1.,y1,r1);
            into.indices.insert(into.indices.end(),{i,i+1,i+2,i+2,i+3,i});
        };
        const double course=std::min(.216,h.y*.047), ledge=modern ? .11 : .19;
        band(ceiling-course,0,ceiling-course,ledge*.48,iron);
        band(ceiling-course,ledge*.48,ceiling-course*.39,ledge,trim);
        band(ceiling-course*.39,ledge,ceiling+.009,ledge,fascia);
        band(ceiling+.009,ledge,ceiling+.009,0,trim);
        if (floors>1.) {
            band(landing-.076,0,landing-.04,.093,iron);
            band(landing-.04,.093,landing+.042,.093,trim);
            band(landing+.042,.093,landing+.052,0,trim);
        }
    }
    // Clamp crossing edges to the roof line. Skip all triangles lying
    // wholly below it, including old lobby, internal decks and soffits.
    auto pos=[&](const Vertex& v) {
        return Vec{v.pos.x*h.x/asset.half.x,v.pos.y*h.y/asset.half.y,v.pos.z*h.z/asset.half.z};
    };
    for (size_t i=0;i<source.indices.size();i+=3) {
        const Vertex* tri[3];
        Vec p[3];
        for (int j=0;j<3;j++) {
            tri[j]=&source.vertices[source.indices[i+j]];
            p[j]=pos(*tri[j]);
        }
        if (std::max({p[0].y,p[1].y,p[2].y})<=ceiling+.01) continue;
        for (int j=0;j<3;j++) {
            const auto& v=*tri[j];
            Vec point=p[j];
            point.y=std::max(ceiling,point.y);
            int part=int(v.material.y);
            Vec uv=v.uv;
            if (part>=46) uv={part==46 ? 6.*v.uv.x : fabs(v.normal.x)>.5?point.z:point.x,
                              point.y-base,0.};
            into.indices.push_back(uint32_t(into.vertices.size()));
            vertex(point,unit({v.normal.x/b.stretch.x,v.normal.y/b.stretch.y,v.normal.z/b.stretch.z}),part,uv);
        }
    }
}
