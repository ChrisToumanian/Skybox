// Street-level metalwork is a separate render batch from the skyline.
// The head, jambs and saddle stay fixed while both glazed leaves move.
static void towerEntrance(Mesh& mesh,const Chart& chart,const Block& b,double angle) {
    const auto d=doorway(b);
    const double edge=d.width*.5, h=d.height;
    const Vec base=b.center+b.axes.world({0,d.bottom(),d.hinge()});
    const auto& name=assets[b.finish/2].name;
    const bool chrome=name=="Glass Plaza Tower" || name=="Construction Tower";
    const bool bronze=name=="Bronze Office Tower" || name=="Gilded Mansard Tower";
    constexpr int iron=7;
    const int inlay=chrome ? 45 : 11;
    const int enamel=chrome || name=="Brick Loft House" ? iron : bronze ? 33 : 8;
    auto section=[&](Frame frame,Vec offset,Vec center,Vec size,int material) {
        const Vec origin=chart.toLocal(base+b.axes.world(offset+frame.world(center)));
        auto vector=[&](Vec p){return chart.axes.local(b.axes.world(frame.world(p)));};
        auto face=[&](Vec side,Vec right,Vec up) {
            Vec n=vector(unit(cross(right,up)));
            auto corner=[&](double u,double v) {
                const Vec p=side+right*u+up*v;
                mesh.vertices.push_back({origin+vector(p),n,{4.6,double(material),0},
                    {u*right.length(),v*up.length(),0}});
            };
            const auto i=uint32_t(mesh.vertices.size());
            corner(-1,-1); corner(1,-1); corner(1,1); corner(-1,1);
            mesh.indices.insert(mesh.indices.end(),{i,i+1,i+2,i,i+2,i+3});
        };
        const Vec x{size.x*.5,0,0},y{0,size.y*.5,0},z{0,0,size.z*.5};
        if (!material) { face({},x,y); return; } // single two-sided pane
        for (double s : {-1.,1.}) {
            face(z*s,x*s,y);
            face(y*s,z*s,x);
            face(x*s,y*s,z);
        }
    };
    auto fixed=[&](Vec c,Vec size,int part){section({},{},c,size,part);};
    fixed({0,-.0245,0},{1.64,.051,.229},inlay);
    fixed({0,h+.061,-.02},{1.776,.122,.224},enamel);
    fixed({0,h+.017,-.02},{1.606,.021,.232},inlay);
    fixed({0,h+.131,-.02},{1.802,.018,.265},iron);
    for (double side : {-1.,1.}) {
        // Put the stop behind the hinge. The stile needs 33 mm of
        // clearance on the street side during the final quarter turn.
        fixed({side*(edge+.103),h*.5,-.02},{.13,h,.214},enamel);
        fixed({side*(edge+.015),h*.5,-.081},{.046,h,.068},iron);
        fixed({side*(edge+.063),h*.5,-.02},{.021,h,.221},inlay);
        fixed({side*(edge+.108),.094,-.012},{.14,.288,.228},iron);
        const Frame rotation=d.swing(side,angle);
        auto leaf=[&](double x,double y,double z,double w,double height,double depth,int part) {
            section(rotation,{side*edge,0,0},{-side*x,y,z},{w,height,depth},part);
        };
        // Enamel stiles, brass inlay, kick plate and paired pull bars.
        for(double x : {.046,edge-.046}) {
            leaf(x,h*.5,0,.074,h-.014,.064,enamel);
            leaf(x,h*.5,0,.012,h-.034,.067,inlay);
        }
        leaf(edge*.5,h-.053,0,edge-.166,.092,.061,enamel);
        leaf(edge*.5,.147,0,edge-.166,.28,.061,enamel);
        leaf(edge*.5,.108,0,edge-.196,.142,.065,inlay);
        leaf(edge*.5,.5*(h+.188),0,edge-.166,h-.386,0.,0);
        leaf(edge*.5,1.84,0,edge-.166,.034,.037,inlay);
        leaf(edge*.5,h-.129,0,edge-.166,.011,.029,inlay);
        for(double dy : {.89,1.29})
            leaf(edge-.054,dy,0,.036,.036,.178,inlay);
        for(double z : {-.089,.089})
            leaf(edge-.054,1.09,z,.026,.502,.026,inlay);
    }
}
