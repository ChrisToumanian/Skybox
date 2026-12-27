// Normalized plant space. A site has one seed and one size for its entire
// lifetime. The flower positions and main axes are chosen before detail is
// culled, so walking toward a plant reveals features on the same stems.
struct GroundFlora {
    Mesh& m;
    Vec base;
    double h, turn, hue;
    bool detail, close, middle;
    const Vec green{.312,.513,.174};
    const Vec shade{.141,.369,.18};
    const Vec honey{.996,.623,.071};
    const Vec cream{.988,.936,.777};
    const Vec red{.973,.194,.083};

    GroundFlora(Mesh& mesh, Vec origin, double size, uint32_t seed, double distance)
        : m(mesh), base(origin), h(size), turn(hash32(seed)*tau/4294967296.),
          hue(.86+.23*hash32(seed+7919u)/4294967296.), detail(distance<9.),
          close(distance<21.), middle(distance<44.) {}

    Vec at(Vec point) const { return base + point*h; }
    Vec ray(double angle) const { return radial(turn+angle); }
    void point(Vec p, Vec n, Vec tint, Species kind=Bloom, double u=.5, double v=.5) {
        m.vertices.push_back({at(p),n,color(kind,tint),{u,v,0}});
    }
    void stalk(Vec a, Vec b, double radius, Vec tint) {
        stem(m,Blade,tint,at(a),at(b),radius*h,radius*h*.65,detail?6:close?4:3);
    }
    // A folded midrib with a lighter tip catches grazing light, even at
    // the edges of the larger tropical leaves.
    void blade(Vec origin, Vec end, Vec side, double width, double arch, Vec tint) {
        bool wide=width>.07;
        double age=std::clamp(.53+.47*dot(side,ray(0.)),0.,1.);
        Vec pigment=tint*(hue*(.92+.14*age))+Vec{.041,.025,.003}*age+Vec{0.,.008,.022}*(1.-age);
        leaf(m, Blade, pigment, at(origin), at(end), side*(width*h), up*(arch*h),
             0, detail ? (wide?8:5) : close ? (wide?5:3) : middle?2:1,
             detail || (close && wide) ? width*h*(.21+.17*age) : 0.);
    }
    void rosetteLeaves(int count, double reach, double rise, double width, Vec tint) {
        int n=close?count:middle?(count+1)/2:4;
        for (int i=0;i<n;++i) {
            double t=.5+.5*sin(3.7*i+turn);
            Vec d=ray(i*2.39996);
            Vec p=d*(reach*(1.-.46*t))+up*(rise*(.41+.73*t));
            blade(d*.023-up*.06,p,cross(d,up),width,rise*.31,tint*(.84+.24*t));
        }
    }
    // Round each bud nearby. At a distance a pair of pyramids stands
    // in for the silhouette of the whole flower head.
    void bud(Vec a, Vec b, double radius, Vec tint) {
        if (close) {
            floret(m,at(a),at(b),radius*h,tint);
            return;
        }
        Vec dir=unit(b-a), u=unit(cross(dir,fabs(dir.z)>.92?Vec{1,0,0}:Vec{0,0,1}));
        Vec v=cross(dir,u), c=a+(b-a)*.57;
        uint32_t k=uint32_t(m.vertices.size());
        point(a,dir*-1,tint*.59);
        point(b,dir,tint*1.17);
        for (Vec n:{u,v,u*-1,v*-1}) point(c+n*radius,n,tint);
        for (uint32_t j=0;j<4;j++) {
            uint32_t p=k+2+j, q=k+2+(j+1)%4;
            m.indices.insert(m.indices.end(),{k,q,p,k+1,p,q});
        }
    }
    // One continuous tube opens into five scalloped lobes. The bell flowers
    // tip down under their own weight. Alpine gentians open toward the sky.
    void trumpet(Vec a, Vec b, double radius, Vec low, Vec high, bool bell) {
        if (!middle) {
            bud(a,b,radius,high);
            return;
        }
        Vec dir=unit(b-a), u=unit(cross(dir,{1,0,0})), v=cross(dir,u);
        int lobes=bell ? 6 : 5;
        int sides=detail?(bell?24:35):close?(bell?18:15):10, rings=detail?(bell?6:8):close?(bell?4:5):3;
        uint32_t first=uint32_t(m.vertices.size());
        for (int j=0;j<=rings;++j) {
            double t=double(j)/rings;
            double r=bell ? .25+.775*sin(t*2.43) : .24+.49*sin(t*1.54)+.28*t*t*t;
            for (int i=0;i<sides;++i) {
                double angle=tau*i/sides;
                Vec d=u*cos(angle)+v*sin(angle);
                double phase=lobes*angle+.37;
                double scallop=cos(phase);
                double rim=smooth(.67,1.,t);
                double lobe=rim*(.53+.47*scallop)*(bell?.116:.179)*(1.+.18*sin(angle*3.));
                double flare=(bell?.062:.128)*smooth(.78,1.,t);
                Vec p=a+(b-a)*(t+lobe)+d*(radius*(r+.87*lobe+.059*scallop+flare));
                Vec n=unit(d+dir*(bell?-.79*cos(t*2.43):-.29-.45*rim)
                              +cross(dir,d)*((.31+.28*rim)*sin(phase)));
                Vec tint=(low+(high-low)*smooth(.0,.95,t))*(.87+(bell?.078:.162)*scallop+.076*t);
                double vein=smooth(.61,1.,scallop)*(1.-.78*rim);
                point(p,n,tint+Vec{.148,.129,.102}*rim+Vec{.202,.224,.157}*vein);
                if (j) {
                    uint32_t k=first+(j-1)*sides+i, q=first+(j-1)*sides+(i+1)%sides;
                    m.indices.insert(m.indices.end(),{k,q,k+sides,k+sides,q,q+sides});
                }
            }
        }
        auto center=uint32_t(m.vertices.size());
        point(a+(b-a)*.48,dir,bell?cream*.55:Vec{.813,.844,.637});
        auto throat=first+(rings-2)*sides;
        for (int i=0;i<sides;++i)
            m.indices.insert(m.indices.end(),{center,throat+i,throat+(i+1)%sides});
        if (detail && !bell) {
            for (int i=0;i<5;++i) {
                Vec d=u*cos(tau*i/5.)+v*sin(tau*i/5.);
                Vec p=a+(b-a)*.79+d*(radius*.31);
                bud(p-dir*(radius*.29),p+dir*(radius*.22),radius*.082,honey);
            }
        }
    }
    void petals(Vec origin, Vec axis, double radius, int count, double width, double curl, Vec tint) {
        if (!middle) {
            bud(origin-axis*(radius*.22),origin+axis*(radius*.5),radius,tint);
            return;
        }
        Vec u=unit(cross(axis,{1,0,0})), v=cross(axis,u);
        for (int j=0;j<count;++j) {
            double angle=turn+tau*j/count;
            Vec d=u*cos(angle)+v*sin(angle), side=cross(axis,d);
            double length=radius*(.97+.112*sin(turn+j*3.6));
            if (detail) {
                petalRibbon(m,at(origin),axis,d,length*h,width,curl+.083*cos(j*2.1),
                            sin(j*1.78+turn),tint);
                continue;
            }
            Vec mid=origin+(d*.51+axis*(.14+.29*curl))*length;
            Vec tip=origin+(d+axis*(curl+.095*cos(j*2.1)))*length;
            Vec normal=unit(axis-d*curl);
            uint32_t k=uint32_t(m.vertices.size());
            point(origin,axis,tint*.65);
            point(mid-side*(width*length),unit(normal-side*.3),tint*.91);
            point(mid+side*(width*length),unit(normal+side*.3),tint);
            m.indices.insert(m.indices.end(),{k,k+1,k+2});
            if (close) {
                Vec rim=tip-d*(length*.146);
                point(rim-side*(width*length*.67),unit(normal-side*.42),tint*1.1);
                point(rim+side*(width*length*.67),unit(normal+side*.42),tint*1.04);
                point(tip,normal,tint*1.18);
                quad(m,k+1);
                m.indices.insert(m.indices.end(),{k+3,k+4,k+5});
            } else {
                point(tip,normal,tint*1.09);
                m.indices.insert(m.indices.end(),{k+1,k+2,k+3});
            }
        }
    }

    void barrelCactus() {
        // Long flutes alternate light and shade from the buried heel to a
        // depressed crown. The pad shader supplies the fine areole clusters.
        Vec jade=Vec{.39,.577,.262}*hue;
        double height=.91+.18*sin(turn);
        int sides=detail?60:close?36:middle?24:9, rings=detail?12:close?8:middle?5:4;
        for (int j=0;j<=rings;++j) {
            double t=double(j)/rings, a=(t-.5)*tau*.5;
            double y=.5+.5*sin(a), r=.39*pow(std::max(0.,cos(a)),.64);
            for (int i=0;i<=sides;++i) {
                double u=double(i)/sides, theta=tau*u+.13*t;
                double rib=middle?cos(12.*tau*u):0.;
                Vec d=ray(theta);
                Vec n=unit(d*cos(a)+up*sin(a)+cross(d,up)*(.51*cos(a)*sin(12.*tau*u)));
                Vec p=d*(r*(1.+.098*rib))+up*(height*y-.087);
                Vec skin=jade*(.61+.49*y+.18*rib+.033*sin(theta*7.+5.*t))+Vec{.014,.027,.061}*(1.-y);
                // The pad material repeats 14 by 6 staggered rows. Place
                // each dot on a raised rib, centred under its needles.
                double s=(12.*u+(j%2 ? 0. : .5))/14.;
                point(p,n,skin+Vec{.137,.089,.008}*(y*y),Pad,s,(j+.5)/6.);
                if (j && i) {
                    uint32_t k=uint32_t(m.vertices.size())-1,q=k-sides-1;
                    m.indices.insert(m.indices.end(),{q-1,q,k-1,k-1,q,k});
                }
            }
        }
        if (close) {
            // Each cluster shares a dark base and three ivory tips.
            for (int i=0;i<12;++i) for (int j=2;j<rings-1;++j) {
                double t=double(j)/rings, angle=(t-.5)*tau*.5;
                Vec d=ray(tau*i/12.+.13*t);
                Vec p=d*(.39*pow(cos(angle),.64)*1.098)+up*(height*(.5+.5*sin(angle))-.087);
                Vec edge=cross(d,up);
                Vec n=unit(d*cos(angle)+up*sin(angle)), along=cross(edge,n);
                auto k=uint32_t(m.vertices.size());
                point(p-edge*.007+n*.001,n,honey*.51);
                point(p+edge*.007+n*.001,n,honey*.77);
                point(p+along*.009+n*.001,n,honey*.69);
                for (int s=0;s<3;++s) {
                    double spin=tau*s/3.+.36*sin(3.1*i+1.7*j);
                    Vec spread=edge*sin(spin)-along*cos(spin);
                    point(p+(n*.047+spread*.044)*(.83+.19*cos(i*2.+j*2.61+s)),up,cream);
                    m.indices.insert(m.indices.end(),{k+s,k+(s+1)%3,k+3+s});
                }
            }
        }
        for (int i=0;i<(middle?4:1);++i) {
            Vec d=ray(i*1.59), root=up*(height-.105)+d*.124;
            Vec axis=unit(up+d*.46);
            petals(root,axis,.097+.011*cos(turn+2.*i),6,.41,.88,i%2?honey:Vec{.978,.422,.076});
            if (middle) bud(root,root+axis*.068,.033,cream);
        }
    }

    void ocotillo() {
        Vec cane{.456,.403,.2};
        for (int i=0;i<(close?9:middle?7:5);++i) {
            Vec d=ray(i*2.39996);
            double t=.5+.5*sin(turn+i*1.91);
            Vec a=d*.09-up*.14, elbow=d*(.19+.41*t)+up*(.72+.35*t)+cross(d,up)*(.113*cos(i*3.7));
            Vec b=d*(.26+.62*t)+up*(2.21-.7*t+.13*cos(i*3.2));
            Vec dir=unit(b-elbow);
            if (middle) {
                stalk(a,elbow,.029,cane*.81);
                stalk(elbow,b,.022,cane);
            } else stalk(a,b,.027,cane);
            if (close) {
                // Clusters of tiny fleshy leaves gather near the raceme.
                for (int k=0;k<(detail?9:5);++k) {
                    Vec p=elbow+(b-elbow)*(.073+(detail?.108:.18)*k);
                    Vec side=ray(k*2.4+i);
                    if (detail) leaf(m,Blade,green*(.76+.046*k),at(p),at(p+side*.08+up*.061),
                                     cross(side,up)*(.029*h),up*(.014*h),0.,3);
                    else blade(p,p+(side*.074+up*.065),cross(side,up),.026,.012,green);
                }
                for (int k=0;k<4;++k) {
                    Vec p=b+dir*(k*.033);
                    Vec end=p+dir*(.102+.009*k)+ray(k*2.4)*(.059-.009*k);
                    bud(p,end,.033,red*(.85+.064*k));
                    if (detail) bud(end-dir*.011,end+dir*.028,.012,honey);
                }
            } else bud(b,b+dir*.171,.055,red);
        }
    }
    void gentian() {
        rosetteLeaves(13,.393,.22,.078,{.219,.417,.179});
        for (int i=0;i<(middle?3:1);++i) {
            Vec d=ray(i*2.11), axis=unit(up+d*(.16+.28*i));
            Vec p=axis*(.245-.026*i);
            stalk(up*(-.065),p,.018,green);
            trumpet(p,p+axis*(.216-.017*i),.073,{.115,.145,.455},{.31,.476,.934},false);
            if (detail) for(int j=0;j<5;++j) {
                Vec side=ray(j*tau/5.+i*.9);
                blade(p-axis*.028,p+axis*.079+side*.051,cross(side,up),.018,.008,shade);
            }
        }
    }
    void paintbrush() {
        for (int i=0;i<(middle?4:2);++i) {
            Vec axis=unit(up+ray(i*2.4)*(.12+i*.17));
            Vec p=axis*(.84+.16*cos(turn+i*1.5));
            stalk(up*(-.06),p,.016,green);
            if (!middle) {
                bud(p*.71,p+axis*.15,.107,red);
                continue;
            }
            int count=detail?18:close?13:8;
            for (int j=0;j<count;++j) {
                double t=.14+.88*j/count;
                Vec d=ray(j*2.4+i), root=p*t;
                Vec tip=root+d*(.23-.147*t)+axis*(.101+.07*t+.022*cos(j*4.3));
                Vec c=t<.57?green*(.73+t*.55):Vec{.956,.105+.31*(t-.57),.047};
                if (t>=.57 && detail) {
                    // Split tips on the scarlet bracts. The sheltered heel
                    // shades from muted olive to the bright exposed margin.
                    auto start=m.vertices.size();
                    blade(root,tip,cross(d,up),.051,.022,c);
                    for (auto k=start;k<m.vertices.size();++k) {
                        auto& v=m.vertices[k];
                        double u=v.uv.x*2.-1., y=v.uv.y;
                        if (y>.79 && y<1.) v.pos=Vec(v.pos)+(axis*.027+cross(d,up)*(.009*u))*(h*u*u);
                        double blend=smooth(.13,.68,y);
                        v.material=color(Blade,(green*.72*(1.-blend)+c*blend)*(.89+.14*y+.089*u));
                    }
                } else blade(root,tip,cross(d,up),t<.57?.027:.051,.018,c);
            }
            bud(p,p+axis*.128,.051,{.997,.381,.084});
        }
    }

    void lupine() {
        if (middle) {
            for (int i=0;i<(close?4:2);++i) {
                Vec p=ray(i*2.4)*(.251+.067*sin(turn+i*1.8))+up*(.238+.074*i);
                stalk(up*(-.07),p,.012,green);
                for (int j=0;j<6;++j) {
                    Vec d=ray(j*tau/6+i*.27);
                    blade(p,p+d*(.25+.045*sin(1.8*j+i))+up*(.068+.057*cos(3.9*j+i)),
                          cross(d,up),.051,.042,{.229,.466,.354});
                }
            }
        }
        int stems=middle?2:1;
        for (int i=0;i<stems;++i) {
            Vec p=up*(1.28-i*.342)+ray(i*2.7)*(.127+.23*i);
            stalk(up*(-.064),p,.016,green);
            if (middle) {
                int n=detail?24:close?20:9;
                for (int j=0;j<n;++j) {
                    double t=double(j)/n;
                    Vec a=p*(.586+.414*t);
                    Vec d=ray(j*2.4+i);
                    Vec tint=Vec{.416,.213,.742}+Vec{.37,.45,.172}*t;
                    Vec end=a+(d*.109+up*.085)*(1.-.72*t);
                    double r=.042*(1.-.52*t);
                    if (detail) {
                        // The lower keel projects forward. Above it the
                        // standard curls out and shows its pale throat.
                        Vec hinge=a+(end-a)*.41;
                        bud(a,end,r*.83,tint*.88);
                        Vec forward=unit(d+up*.52);
                        Vec normal=unit(up-d*.52);
                        petalRibbon(m,at(hinge),normal,forward,h*r*1.51,.75,.69,.23*sin(j*1.4),tint);
                        bud(hinge,hinge+(forward*.84+normal*1.03)*r,r*.293,cream);
                    } else bud(a,end,r,tint);
                }
            } else bud(p*.56,p,.114,{.506,.326,.825});
        }
    }
    void susan() {
        for (int i=0;i<(middle?4:2);++i) {
            Vec d=ray(i*2.39996);
            Vec p=up*(.91+.27*cos(turn+i*2.4))+d*(.173+.092*i);
            Vec axis=unit(up+d*(.27+.19*i));
            stalk(up*(-.064),p,.016,green);
            if (middle) {
                for (int j=0;j<3;++j) {
                    Vec q=ray(i*2.4+2.52*j), root=p*(.23+.156*j);
                    blade(root,root+q*.229+up*.109,cross(q,up),.062,.035,green);
                }
            }
            petals(p,axis,.143+.013*sin(turn+i*2.1),close?12:7,.19,-.31,honey);
            if (middle) {
                bud(p-axis*.019,p+axis*.059,.055,{.298,.132,.071});
                if (detail) for(int j=0;j<7;++j) {
                    Vec q=ray(j*tau/7.);
                    Vec tip=p+axis*.044+unit(q-axis*dot(q,axis))*.042;
                    bud(tip-axis*.016,tip,.009,{.798,.373,.044});
                }
            }
        }
    }

    void woodlandBells() {
        rosetteLeaves(6,.48,.59,.128,{.252,.53,.204});
        for (int i=0;i<(middle?2:1);++i) {
            Vec d=ray(2.9*i);
            auto curve=[&](double t) {
                double y=(.87+.093*i)*(1.-(1.-1.34*t)*(1.-1.34*t))-.058;
                return up*y+d*(.412*t*t-.048*sin(t*4.));
            };
            int segments=detail?12:close?8:middle?4:2;
            for (int j=0;j<segments;++j)
                stalk(curve(double(j)/segments),curve(double(j+1)/segments),.015-.006*j/segments,green);
            int count=close?5:middle?3:1;
            for (int j=0;j<count;++j) {
                double t=middle?.5+.5*j/(count-1):1.;
                Vec a=curve(t);
                Vec b=a+cross(d,up)*(j%2?.042:-.042)-up*(.162-.105*t+.024*sin(4.1*j+i));
                stalk(a,b,.008,green);
                double size=1.26-.37*t;
                trumpet(b,b+(d*(.034-.027*t)-up*.097+cross(d,up)*(.019*cos(3.2*j)))*size,
                        .054*size,{.81,.867,.593},{.998,.984,.925},true);
            }
        }
    }
    void trillium() {
        for (int i=0;i<(middle?2:1);++i) {
            Vec d=ray(2.51*i), p=d*(.066+i*.243)+up*(.461-.116*i);
            stalk(d*(.018+.157*i)-up*.075,p,.016,shade);
            for (int j=0;j<3;++j) {
                Vec q=ray(tau*j/3+i*.48);
                blade(p,p+q*(.417-i*.098)-up*(.082+.056*cos(4.2*j+i)),cross(q,up),.148,
                      .083+.023*cos(j*3.+i),shade*1.32);
            }
            Vec axis=unit(up+d*(.451-.16*i));
            stalk(p,p+axis*.113,.014,green);
            Vec bloom=p+axis*.113;
            petals(bloom,axis,.192,3,.419,.634,{.771,.089,.174});
            if (middle) {
                if (detail) {
                    Vec u=unit(cross(axis,{1,0,0})),v=cross(axis,u);
                    for(int j=0;j<3;++j) {
                        double angle=turn+(j+.5)*tau/3.;
                        Vec q=u*cos(angle)+v*sin(angle);
                        leaf(m,Blade,green*.85,at(bloom),at(bloom+q*.158-axis*.041),
                             cross(axis,q)*(.043*h),axis*(.021*h),0.,3,.007*h);
                    }
                }
                for (int j=0;j<(detail?3:5);++j)
                    bud(bloom,bloom+axis*.086+ray(j*(detail?2.094:1.257))*.043,.011,honey);
            }
        }
    }

    void heliconia() {
        rosetteLeaves(8,.99,1.36,.148,{.151,.502,.244});
        auto p=up*1.68+ray(.4)*.166;
        stalk(up*(-.102),p*(middle?.916:.884),.029,green);
        auto across=ray(.043);
        for (int j=0;j<(middle?6:4);++j) {
            double t=j/(middle?6.:4.);
            Vec d=unit(across+cross(across,up)*(.27*sin(j*2.)))*(j%2?-1.:1.);
            Vec a=p*(.553+.43*t), b=a+d*(.431-.22*t)+up*(.171+.099*t);
            if (detail) {
                // A folded boat-shaped bract, alternating across the
                // stalk, with a tiny yellow flower emerging at its lip.
                Vec side=cross(d,up);
                for (int k=0;k<=7;k++) {
                    double x=double(k)/7.;
                    double w=sin(3.14159265*x);
                    Vec mid=a+(b-a)*x-up*(.075*w);
                    Vec tint=red*(.84+.23*x)+Vec{.154,.529,.028}*smooth(.53,.98,x);
                    auto start=uint32_t(m.vertices.size());
                    for (int s=-1;s<=1;s++) {
                        Vec v=mid+(side*(s*.066)+up*(s*s*.14))*w;
                        point(v,unit(side*double(s)-up*.51),tint*(.71+.29*s*s));
                    }
                    if(k) for(int s=0;s<2;s++){
                        auto q=start-3+s;
                        m.indices.insert(m.indices.end(),{q,q+3,q+1,q+1,q+3,q+4});
                    }
                }
                Vec q=a+(b-a)*.4;
                bud(q,q+up*.102+d*.059,.028,honey);
            } else {
                blade(a,b,cross(d,up),.103,-.044,red);
            }
            if (middle && !detail) {
                Vec q=a+(b-a)*.36;
                bud(q,q+up*.133+d*.052,.049,honey);
                bud(a,b,.078,{.92,.107,.062});
            }
        }
    }
    void spiderLily() {
        rosetteLeaves(11,.789,.612,.069,{.222,.532,.227});
        Vec p=up*.914+ray(0.)*.059;
        stalk(up*(-.081),p,.026,green);
        for (int i=0;i<(middle?3:1);++i) {
            Vec d=ray(2.17*i), axis=unit(up+d*(i==0?.16:1.52));
            Vec a=p+axis*(i==0?.264:.302);
            stalk(p,a,.013,green);
            petals(a,axis,.248,6,.091,-.69,{.998,.973,.858});
            if (middle) {
                trumpet(a,a+axis*.083,.064,{.711,.825,.399},cream,false);
                if (close) {
                    for (int j=0;j<5;++j) {
                        Vec b=a+axis*.183+ray(1.257*j)*.078;
                        stalk(a,b,.005,cream);
                        bud(b,b+d*.029,.01,honey);
                    }
                }
            }
        }
    }

    void grow(GroundKind kind) {
        size_t first=m.vertices.size();
        switch (kind) {
        case GroundKind::BarrelCactus: barrelCactus(); break;
        case GroundKind::Ocotillo: ocotillo(); break;
        case GroundKind::Gentian: gentian(); break;
        case GroundKind::Paintbrush: paintbrush(); break;
        case GroundKind::Lupine: lupine(); break;
        case GroundKind::BlackEyedSusan: susan(); break;
        case GroundKind::LilyOfTheValley: woodlandBells(); break;
        case GroundKind::RedTrillium: trillium(); break;
        case GroundKind::Heliconia: heliconia(); break;
        case GroundKind::SpiderLily: spiderLily(); break;
        case GroundKind::Original: return;
        }
        // Continuous displacement across stalk, flower and leaf junctions.
        double wind=kind==GroundKind::BarrelCactus?0.:kind==GroundKind::Ocotillo?.012:.037;
        for (auto i=first;i<m.vertices.size();++i) {
            auto& v=m.vertices[i];
            v.uv.z=float(wind*std::max(0.,v.pos.y-base.y));
        }
    }
};
