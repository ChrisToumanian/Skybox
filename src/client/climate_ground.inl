// Included with the other ground-flora generators in plants.cpp.
void cushion(Mesh& m,Vec base,double h,double spin,uint32_t seed,double dist) {
    // Arctic campion grows in tight, rounded cushions. Put the flowers
    // on that same curved surface, even as we decimate the rim.
    const bool close=dist<7.;
    Vec green{.271,.397,.119};
    auto point=[&](Vec d,double r) {
        double bumps=.023*sin(15.*d.x*r+spin)*cos(11.*d.z*r)+.024*sin(9.*d.z*r+spin)*r;
        return base+(d*(.69*r)+up*(.312-.414*r*r+bumps))*h;
    };
    int rings=close?7:3, sides=close?20:10;
    auto first=uint32_t(m.vertices.size());
    for(int j=0;j<=rings;++j) {
        double t=double(j)/rings;
        for(int i=0;i<=sides;++i) {
            double a=spin+tau*i/sides;
            Vec d=radial(a);
            double ripple=.21*sin(5.*a+7.*t)*t+.19*sin(7.*a-4.*t)*t;
            Vec p=point(d,t);
            Vec tint=green*((.95-.61*t*t)*(1.+ripple));
            m.vertices.push_back({p,unit(up+d*t*1.18),color(Crown,tint),{1.-t,spin+cos(a)*t,0.}});
            if(i && j) {
                auto v=first+j*(sides+1)+i;
                m.indices.insert(m.indices.end(),{v-sides-2,v-1,v});
                if(j>1) m.indices.insert(m.indices.end(),{v-sides-2,v,v-sides-1});
            }
        }
    }
    if (dist<18.) for(int i=0;i<(close?104:24);++i) {
        Dice tuft{hash32(seed+41*i)};
        double r=.945*sqrt((i+tuft.roll())/(close?104.:24.));
        Vec d=radial(spin+2.4*i+tuft.between(-.28,.28)), side=cross(d,up);
        Vec axis=unit(up+d*r), p=point(d,r);
        Vec shade=green*tuft.between(.84,1.32)+Vec{.036,.014,.019};
        double size=close?tuft.between(.094,.178):.22;
        Vec twist=unit(side+cross(side,axis)*tuft.between(-1.52,1.52));
        auto bladeStart=m.vertices.size();
        Vec bank=cross(twist,axis);
        leaf(m,Brush,shade,p-bank*(size*h*.76),p+bank*(size*h*.76)+axis*(size*h*.28),
             twist*(size*h),axis*(size*h*.29),0.,2);
        if(close) leaf(m,Brush,shade,p-twist*(size*h*.6),p+twist*(size*h*.6)+axis*(size*h*.24),
                       bank*(size*h),axis*(size*h*.18),0.,2);
        for(auto k=bladeStart;k<m.vertices.size();++k)
            m.vertices[k].normal=unit(axis+Vec(m.vertices[k].normal)*.37);
    }
    for (int i=0;i<(close?22:9);++i) {
        Dice bud{hash32(seed+17*i)};
        Vec d=radial(spin+i*2.4);
        double r=.818*sqrt(fmod(.317*i+bud.between(.12,.29),1.));
        Vec p=point(d,r), axis=unit(up+d*r);
        Vec core=p+axis*(.062*h);
        double radius=bud.between(.081,.117)*h;
        Vec pink=Vec{.77,.132,.416}+Vec{.15,.32,.311}*bud.roll();
        if(close) {
            Vec side=cross(d,up), along=cross(side,axis);
            stem(m,SedgeBlade,green,p,core,radius*.19,radius*.15,3);
            for(int j=0;j<5;++j) {
                double a=spin+j*tau/5.;
                petalRibbon(m,core,axis,side*cos(a)+along*sin(a),radius,.51,.27,.16,pink);
            }
            floret(m,core,core+axis*(radius*.37),radius*.255,{.963,.763,.38});
        } else {
            Vec side=cross(d,up)*radius;
            leaf(m,Bloom,pink,core-d*radius,core+d*radius,side,axis*(radius*.49),0.,2);
        }
    }
}

void climateGround(Mesh& m,Vec base,double h,uint32_t seed,double dist,double patch,int variant,int card) {
    Dice plant{seed};
    double spin=plant.roll()*tau;
    bool cotton=variant==cottonGrass, cushionPlant=variant==mossCampion;
    Vec straw{.817,.653,.334};
    Vec foliage=cotton ? Vec{.506,.524,.164} : Vec{.634,.591,.23};
    Vec green=foliage*plant.between(.84,1.1)+Vec{.19,.09,.02}*patch;
    Vec root=base-up*(.111*h);
    // The threshold is shared with finishLeaves in mesh.cpp. Only switch
    // the entire tuft to its pack silhouette when the material does.
    if (card>=0 && dist>grassLod(seed)) {
        Vec tint=cushionPlant ? Vec{.351,.437,.167} : cotton ? green : straw;
        Vec side=radial(spin)*(h*(cushionPlant?.71:cotton?.636:.89));
        leaf(m,Species(Spruce+card),tint,root,base+up*(h*(cushionPlant?.436:1.13)),side,{},.046*h);
        return;
    }
    if (cushionPlant) return cushion(m,base,h,spin,seed,dist);
    bool close=dist<9., mid=dist<21.;
    // Persistent clump and the older, rust-coloured skirt below the stems.
    for(int i=0;i<(mid?4:2);++i) {
        Vec d=radial(spin+2.4*i);
        Vec p=root+d*h*.092;
        Vec tint=(i==2 ? (cotton?Vec{.641,.347,.135}:straw) : green)*plant.between(.85,1.14);
        Vec tip=p+(up*plant.between(.448,.788)+d*.228)*h;
        leaf(m,i%2?Sedge:Meadow,tint,p,tip,cross(up,d)*(h*.684),up*h*.077,.031*h,close?3:1);
    }
    if(close) for(int k=0;k<17;++k) {
        Vec d=radial(spin+k*2.4);
        Vec p=root+d*h*.111;
        Vec tip=p+(up*plant.between(.18,.76)+d*plant.between(.17,.45))*h;
        leaf(m,SedgeBlade,k%4?green:straw,p,tip,cross(up,d)*(h*.012),up*h*.211,.037*h,4);
    }
    // Fine silver awns lean with the prevailing wind, unlike the round,
    // upright cotton heads. Each stem keeps its heading between LODs.
    Vec wind=radial(.84+.52*patch);
    for(int i=0;i<(close?9:mid?6:3);++i) {
        Dice bloom{hash32(seed+13*i)};
        Vec d=radial(spin+i*2.4), side=cross(up,d);
        Vec p=base+d*h*.092;
        Vec tip=p+(up*bloom.between(.63,.964)+d*bloom.between(.05,.339)
                   +wind*(cotton?.031:.177))*h;
        Vec axis=unit(tip-p);
        double flex=h*.046;
        if(close) stem(m,SedgeBlade,green,p,tip,h*.006,h*.003,3,0.,spin,flex);
        else leaf(m,SedgeBlade,green,p,tip,side*(.013*h),{},flex);
        if(cotton) {
            Vec ivory{.922,.884,.776};
            Vec end=tip+axis*h*bloom.between(.103,.145);
            if(close) {
                auto first=m.vertices.size();
                floret(m,tip-axis*h*.021,end,h*.057,ivory,flex);
                for(int k=0;k<7;++k) {
                    Vec tuft=radial(spin+k*tau/7.);
                    leaf(m,Bloom,ivory,tip,end+tuft*h*.029,cross(up,tuft)*h*.026,
                         tuft*(h*bloom.between(.037,.052)),flex,3,0.,flex);
                    leaf(m,Bloom,ivory,tip,end+tuft*h*.044-axis*h*.019,cross(up,tuft)*h*.013,
                         tuft*(h*bloom.between(.029,.046)),flex,2,0.,flex);
                }
                // Keep the softly lit cotton head continuous where the
                // individual strands curl away from its rounded centre.
                for(auto k=first;k<m.vertices.size();++k) {
                    auto& v=m.vertices[k];
                    Vec dir=unit(Vec(v.pos)-(tip+end)*.5);
                    v.normal=unit(dir*.64+up*.57);
                    v.material=color(Bloom,ivory*(.926+.105*dir.y));
                }
            } else for(Vec across:{side,d})
                leaf(m,Bloom,ivory,tip,end,across*(.073*h),{},flex,2,0.,flex);
        } else {
            Vec gust=unit(wind+d*.68);
            Vec end=tip+(axis*bloom.between(.139,.282)+gust*bloom.between(.21,.439))*h;
            Vec bow=up*(h*bloom.between(.041,.088));
            Vec light{.908,.777,.513};
            leaf(m,Bloom,light,tip,end,cross(up,gust)*h*.012,bow,h*.067,mid?4:2,0.,flex);
            if(close) for(int k=1;k<=8;++k) {
                double t=.092*k;
                Vec q=tip+(end-tip)*t+bow*(4*t*(1.-t));
                Vec hair=q+(end-tip)*.4+(side*(.051*sin(k*2.4))+up*(.089-.106*t))*h;
                leaf(m,Bloom,light,q,hair,side*h*.006,bow*.24,h*.073,2,0.,flex);
            }
        }
    }
}
