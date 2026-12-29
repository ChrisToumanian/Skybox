// Included in grove.cpp alongside the tapered branch and canopy builders.
// The branch seeds are independent of foliage detail. A step across a
// detail boundary should never move the forks or change a tree's tint.
void blackSpruce(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    const bool near=dist<27., mid=dist<59.;
    Dice tree{seed};
    double spin=tree.roll()*tau, skirt=tree.range(.14,.31);
    Vec tip=base+(up+radial(spin)*tree.range(.012,.067))*h;
    Vec bark{.30,.217,.158}, green=Vec{.141,.304,.233}*tree.range(.93,1.17);
    limb(m,bark,base-up*(.1*h),base,tip-up*(h*.4),tip,.015*h,.0009*h,
         near?10:5,near?6:3,Bark);
    // Narrow, irregular spire with a tuft above the older drooping branches.
    for (int k=0;k<15;++k) {
        double t=k/15., axis=mix(skirt,.954,t);
        double radius=h*(.133-.083*t)*(.83+.17*cos(t*15.)+.2*smooth(.76,.93,t));
        for (int j=0;j<(mid?6:4);++j) {
            Dice b{hash32(seed+37*k+j)};
            Vec d=radial(spin+spiral*k+tau*j/6+b.range(-.12,.12)), side=cross(up,d);
            Vec start=base+(tip-base)*(axis+b.range(-.022,.022));
            double reach=radius*b.range(.64,1.17)*(mid?1.:1.07);
            Vec end=start+(d+up*(t*.7+b.range(-.63,-.24)))*reach;
            Vec shade=green*(b.range(.77,1.17)+t*.16);
            Vec arc=up*(-.19*reach);
            leaf(m,Spruce,shade,start,end,side*((mid?.61:.91)*reach),arc,.029,near?3:1);
            if (mid) {
                leaf(m,Fir,shade*1.07,start,end+up*(reach*.12),
                     (side*.27+up*.53)*reach,arc,.03,near?2:1);
            }
            if (near && j%2==0) {
                limb(m,bark,start,start+d*reach*.27,end-up*reach*.1,end,.0025*h,.0005*h,3,2,Bark);
                for(int sign:{-1,1}) {
                    Vec p=start+(end-start)*.58+arc;
                    leaf(m,Spruce,shade*1.12,p,p+(d*.57+side*(sign*.29)+up*.17)*reach,
                         (up*.22+side*.27)*reach,{},.039,1,0.,.015);
                }
            }
        }
    }
    for(int k=0;k<3;++k)
        leaf(m,Spruce,green*1.24,tip-up*(h*.19),tip+up*(h*.013),
             radial(spin+k*tau/6.)*(h*.052),{},.042);
}

// Haloxylon has a short, broken-looking trunk and jointed green shoots
// instead of a broad crown. Let the sky show through the fine fans.
void saxaul(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    Dice tree{seed};
    bool close=dist<18., med=dist<42.;
    double spin=tree.roll()*tau;
    Vec bark{.468,.332,.211}, green{.438,.513,.211};
    Vec fork=base+(up*.132+radial(spin)*.071)*h;
    limb(m,bark,base-up*h*.11,base,base-radial(spin)*(.084*h)+up*h*.10,fork,.051*h,.036*h,
         close?9:5,close?6:3,Bark);
    for(int i=0;i<6;++i) {
        Dice b{hash32(seed+17*i)};
        Vec d=radial(spin+spiral*i), side=cross(up,d);
        double span=i%3==0 ? .09 : b.range(.266,.469);
        Vec p=fork+(d*span+up*(b.range(.48,.59)-.48*span))*h;
        Vec a=fork+(d*span*.16+up*.219+side*b.range(-.12,.15))*h;
        Vec c=p-(d*.199+up*.18+side*.19)*h;
        Vec joint=curve(base-up*h*.11,base,base-radial(spin)*(.084*h)+up*h*.10,fork,.86+.023*i);
        limb(m,bark*1.12,joint,a,c,p,h*.026,h*.007,close?7:4,close?7:3,Bark);
        for(int k=0;k<5;++k) {
            double t=k==0 ? 1. : b.range(.32,.89);
            Vec q=curve(joint,a,c,p,t), v=unit(d*.71+side*b.range(-1.,1.)+up*b.range(.46,1.4));
            Vec end=q+v*b.range(.13,.33)*h;
            auto elbow=q+(end-q)*.36+side*h*.059;
            limb(m,bark*.92,q,elbow,end-v*h*.12,end,h*.012,h*.0027,3,close?4:2,Bark);
            Vec tint=green*b.range(.71,1.13);
            if (k==4) continue; // Bare tips among the jointed green shoots.
            Vec direction=unit(v+up*.7);
            Vec start=end-v*h*.074;
            auto tip=end+direction*h*.125;
            leaf(m,Fern,tint,start,tip,side*h*.094,side*h*.023,.033,2);
            if (med) leaf(m,Sedge,tint*.87,start,tip+side*h*.053,d*h*.088,up*h*.028,.032,2);
            if (close) for (int j=0;j<7;++j) {
                Vec shoot=radial(spin+j*spiral);
                Vec dir=unit(v*.48+shoot+up*.35);
                Vec fin=end+dir*h*.134;
                leaf(m,SedgeBlade,tint*1.17,end,fin,cross(shoot,up)*(h*.009),
                     (side*.014+up*.036)*h,.018,3);
                if (!(j%2)) leaf(m,Fern,tint,fin-shoot*h*.041,fin+dir*h*.083,
                                  cross(shoot,up)*h*.036,{},.026);
            }
        }
    }
}

// A kapok has tall, blade-shaped buttresses, unlike the rounded prop roots
// of a red mangrove. The changing radius is most apparent at eye height.
void buttress(Mesh& m, Vec base, Vec out, double h, Vec bark, double rise, double span) {
    Vec across=cross(out,up);
    auto first=uint32_t(m.vertices.size());
    for(int i=0;i<=6;++i) {
        double t=i/6., u=1.-t;
        Vec root=base+out*(span*h*t)+across*(h*.025*sin(t*4.));
        Vec ridge=root+up*(h*(rise*u*u+.022));
        double width=h*(.008+.021*u);
        for (int k=-1;k<=1;++k) {
            Vec point=k ? root+across*(width*k)-up*(h*.077) : ridge;
            Vec normal=unit(across*k+up*(k?.12:1.)+out*(.76*u));
            m.vertices.push_back({point,normal,paint(SmoothBark,bark*(k?.65:.96)),
                                  {.5+k*.22,t*h*span,0}});
        }
        if(i) for(int j=0;j<2;++j) {
            uint32_t n=first+3*i+j;
            connect(m,n-3,n-2,n,n+1);
        }
    }
}

void broadClimateTree(Mesh& m, Vec base, double h, uint32_t seed, double dist, TreeForm form) {
    bool near=dist<26., med=dist<57.;
    // Keep the same seeded forks and individual crowns through the middle
    // distance. Spend fewer triangles on the tubes as they narrow on screen.
    bool compact=dist>98.;
    bool olive=form==TreeForm::Olive, savanna=form==TreeForm::Acacia;
    bool kapok=form==TreeForm::Kapok, tidal=form==TreeForm::Mangrove;
    Dice tree{seed};
    double spin=tau*tree.roll();
    Vec wind=radial(spin);
    Vec green=(olive ? Vec{.352,.491,.297} : savanna ? Vec{.429,.528,.134} :
               kapok ? Vec{.179,.401,.132} : Vec{.114,.376,.166})*tree.range(.93,1.09);
    Vec bark=olive ? Vec{.432,.353,.268} : savanna ? Vec{.323,.226,.148} :
             kapok ? Vec{.428,.391,.296} : Vec{.437,.234,.14};
    Species surface=kapok ? SmoothBark : Bark;
    double trunkH=kapok ? .552 : tidal ? .475 : olive ? .271 : .379;
    double width=h*(kapok ? .027 : tidal ? .034 : olive ? .081 : .045);
    Vec foot=tidal ? base+up*(h*.122) : base-up*(h*.129);
    Vec middle=base+up*(h*trunkH*.49);
    Vec fork=base+(up*trunkH+wind*tree.range(.018,.094))*h;
    Vec bend=wind*(h*(kapok?.035:olive?.16:.095));
    limb(m,bark,foot,middle-bend,middle+bend*1.34,fork,width,width*.64,
         compact?3:near?13:med?8:5,compact?3:near?9:4,surface);
    if (olive && med) {
        // Two ridges twist forward and split below the first fork.
        for (int k:{-1,1}) {
            Vec s=cross(wind,up)*(width*k);
            limb(m,bark*1.09,foot+s,middle+s-bend*1.63,middle+bend*1.43-s,
                 fork-s*.53,width*.5,width*.24,near?7:4,near?7:4,Bark);
        }
    }
    if (tidal || (kapok && dist<80.)) {
        for (int k=0;k<(tidal?9:6);++k) {
            Dice root{hash32(seed+994*k)};
            Vec d=radial(spin+spiral*k), side=cross(up,d);
            if (kapok) {
                buttress(m,base,d,h,bark,root.range(.16,.37),root.range(.12,.24));
                continue;
            }
            Vec start=curve(foot,middle-bend,middle+bend*1.34,fork,k==0?0.:root.range(.07,.78));
            Vec end=base+(d*root.range(.22,.49)-up*.132)*h;
            Vec a=start+(d*.23+up*.017+side*.053)*h;
            Vec c=end+(up*.36-d*.11)*h;
            limb(m,bark,start,a,c,end,h*.021,h*.006,compact?3:near?7:4,compact?2:near?7:3,Bark);
            if (med) {
                Vec branch=curve(start,a,c,end,.53);
                Vec toe=end+(side*.139+d*.042)*h;
                limb(m,bark*.88,branch,branch+side*h*.102,toe+up*h*.23,toe,
                     h*.011,h*.004,near?5:3,near?4:2,Bark);
            }
        }
    }
    // Forks reach upward in the olive, outward under the umbrella, and
    // alternate in height along the trunk of the emergent canopy.
    int arms=kapok?8:7;
    for (int i=0;i<arms;++i) {
        Dice b{hash32(seed+117*i)};
        Vec out=radial(spin+i*spiral), side=cross(up,out);
        Vec joint=curve(foot,middle-bend,middle+bend*1.34,fork,1.-.053*(i%4));
        double band=i==0 ? 0. : i%3==0 ? .47 : 1.;
        double reach=h*band*(savanna?.627:kapok?.314:.395)*b.range(.87,1.17);
        double rise=kapok ? .913-.175*band : savanna ? .907-.114*band : .855-.154*band;
        Vec top=fork+out*reach+up*(h*(rise-trunkH+b.range(-.056,.065)));
        Vec a=fork+(out*(reach*(savanna?.32:.24))+side*h*b.range(-.083,.083)+up*h*(savanna?.126:.132));
        Vec c=top-out*(reach*.09)-up*h*(savanna?.228:.194);
        double thickness=width*(olive?.39:savanna?.55:.50);
        limb(m,bark*1.09,joint,a,c,top,thickness,h*.005,compact?3:near?8:4,compact?2:near?7:3,surface);
        double radius=h*(kapok?.171:savanna?.27:.236)*b.range(.86,1.14);
        double depth=savanna?.367:kapok?.693:.9;
        Vec tint=green*b.range(.81,1.19);
        auto start=m.vertices.size();
        crown(m,top,radius,tint,hash32(seed+31*i),dist,depth,compact);
        // Flatten only the foliage. The sunlit umbrella is much thinner
        // than its span, and the open space below exposes long, low forks.
        double aspect=savanna?.43:kapok?.72:olive?.82:.84;
        for(auto k=start;k<m.vertices.size();++k) {
            auto& v=m.vertices[k];
            v.pos.y=float(top.y+(v.pos.y-top.y)*aspect);
            v.normal=unit({v.normal.x,v.normal.y/aspect,v.normal.z});
        }
        if(med) {
            Vec q=curve(joint,a,c,top,.67);
            Vec p=q+side*(radius*.67)+out*(radius*.12)+up*(radius*(savanna?.45:.56));
            limb(m,bark*.91,q,q+side*radius*.32,p-up*radius*.3,p,h*.009,h*.002,
                 near?5:3,near?3:1,surface);
            leaf(m,Brush,tint*.81,q,p+up*radius*.31,out*(radius*.59),up*radius*.25,.032,near?3:1);
            if((kapok || savanna) && i) {
                Vec knot=curve(joint,a,c,top,.44),twig=top+side*(radius*.6);
                limb(m,bark,knot,knot+side*radius*.665+up*radius*.44,twig-up*radius*.61,
                     twig,h*.012,h*.003,near?6:3,near?5:3,surface);
            }
            if(near) {
                // A silver underside on the olive, glossy mangrove leaves
                // and yellow-green leaflet tips under the dry canopy.
                for(int j=0;j<9;++j) {
                    Vec d=radial(spin+j*spiral), bank=cross(d,up);
                    Vec u=unit(d+up*(.39*sin(j*5.)));
                    Vec color=olive && j%2 ? Vec{.635,.701,.505} : tint*(.83+.093*(j%5));
                    double scale=olive?.26:tidal?.34:.38;
                    Vec stalk=p+up*(radius*.023*j);
                    leaf(m,savanna?Fern:Blade,color,stalk,stalk+u*(radius*scale),
                         bank*(radius*scale*(olive?.103:.23)),up*(radius*.095),.029,4);
                }
            }
            if(kapok && (i%2)==0) {
                Vec from=curve(joint,a,c,top,.79);
                Vec to=curve(joint,a,c,top,.27);
                limb(m,green*.59,from,from-up*h*.34,to-up*h*.172,to,h*.0015,h*.0013,
                     3,near?9:4,Bark);
            }
        }
    }
}

void treeFern(Mesh& m, Vec base, double h, uint32_t seed, double dist) {
    Dice tree{seed};
    double spin=tree.roll()*tau;
    Vec tip=base+(up*.684+radial(spin)*tree.range(.03,.12))*h;
    Vec bark{.325,.202,.123}, green{.185,.489,.171};
    bool near=dist<25., mid=dist<55.;
    limb(m,bark,base-up*h*.119,base,tip-up*h*.4,tip,h*.059,h*.043,
         near?11:6,near?7:3,PalmTrunk);
    for(int k=0;k<19;++k) {
        Dice b{hash32(seed+93*k)};
        double age=k/18.;
        Vec d=radial(spin+spiral*k), side=cross(up,d);
        Vec p=tip+d*h*.019;
        Vec end=p+(d*(.19+.432*sin(age*2.74))+up*(.33-.82*age))*h*b.range(.84,1.09);
        Vec arc=up*(h*(.057+.191*age))+side*(h*b.range(-.052,.052));
        Vec color=(age>.895?Vec{.546,.361,.149}:green+Vec{.19,.134,.008}*(1.-age))*b.range(.81,1.12);
        auto radius=h*(.078+.036*sin(age*3.1));
        leaf(m,Fern,color,p,end,side*radius,arc,.047,near?8:mid?5:2);
        if(mid) {
            limb(m,color*.76,p,p+(end-p)/3.+arc*(4./3.),p+(end-p)*(2./3.)+arc*(4./3.),end,
                 h*.006,h*.0006,3,near?7:3,Bark);
            if(near) for(int j=1;j<10;++j) {
                double t=j*.091;
                Vec root=p+(end-p)*t+arc*(4.*t*(1.-t));
                Vec tangent=unit(end-p+arc*(4.-8.*t));
                double len=radius*.77*sin(3.14*t);
                for(int sign:{-1,1}) {
                    Vec fin=root+(side*sign+tangent*.63-up*.22)*len;
                    leaf(m,Fern,color,root,fin,tangent*(h*.019),up*h*.012,.019,2);
                }
            }
        }
    }
}
