// Included by mesh.cpp inside namespace skybox. Keep the ridge silhouettes
// fixed on the planet while the normal, moving ground rings snap to the player.
bool basinMeshActive(const Planet& p,const Chart& chart) {
    return basin::region(p,chart.origin).has_value();
}

Mesh basinMesh(const Planet& p,const Chart& chart) {
    Mesh mesh;
    if (!basinMeshActive(p,chart)) return mesh;
    const Frame site=*basin::region(p,chart.origin);

    // A single continuous fan of columns. The extra width outside the main
    // view takes few samples, with no separate LOD boundaries on the skyline.
    constexpr int cols=977, rows=2785;
    auto depthAt=[](int j) {
        if (j<192) return 128.+132.*j/192.;
        if (j<1376) return 260.+520.*(j-192)/1184.;
        if (j<2688) return 780.+1436.*(j-1376)/1312.;
        return 2216.+200.*(j-2688)/96.;
    };
    auto lateral=[=](int i,double depth) {
        double t=2.*i/(cols-1)-1., t4=t*t*t*t, t8=t4*t4;
        return t*(.20*depth+12.+t8*t8*(.015*depth+52.));
    };
    mesh.vertices.reserve(rows*cols+240000);
    mesh.vertices.resize(rows*cols);
    mesh.indices.reserve((rows-1)*(cols-1)*6+240000);
    mesh.indices.resize((rows-1)*(cols-1)*6);
    // Write disjoint rows directly to their final positions. Finish every
    // elevation before the normal pass reads across the stripe boundaries.
    auto parallel=[=](auto work) {
        std::array<std::future<void>,7> jobs;
        for (int i=0;i<7;++i)
            jobs[i]=std::async(std::launch::async,work,rows*i/8,rows*(i+1)/8);
        work(rows*7/8,rows);
        for (auto& job:jobs) job.get();
    };
    parallel([&](int begin,int end) {
        for (int j=begin;j<end;++j) {
            double d=depthAt(j);
            for (int i=0;i<cols;++i) {
                double x=lateral(i,d);
                Vec n=basin::axis(site,p.radius,x,d);
                Sample s=sample(p,n);
                // A turned-down outer lip meets the coarser moving rings
                // even where they interpolate across a steep gully.
                double lip=smooth(7.,0.,basinInset(x,d))*(.018+(.29+d*.0016)*smooth(146.,210.,d));
                Vec pos=chart.toLocal(n*(p.radius+s.height-lip));
                Point v{pos,s.wash,s.rock,s.height,s.heat,s.moisture,s.dune,s.river};
                if (s.latitude>=0.) {
                    auto cover=groundCover::surfaceAt(s);
                    v.pigment=cover.color;
                    v.snow=float(cover.snow);
                }
                mesh.vertices[j*cols+i]={pos,{}, {.25*s.dune,s.wash,s.rock},groundCoords(v)};
            }
        }
    });
    parallel([&](int begin,int end) {
        for (int j=begin;j<end;++j) for (int i=0;i<cols;++i) {
            uint32_t k=j*cols+i, l=k+cols;
            auto& v=mesh.vertices[k];
            // Centered differences keep normals continuous where an oblique
            // slip face crosses a cell boundary.
            auto tangent=[&](int stride,int offset,int count) {
                Vec pos=v.pos;
                if (offset==0) return Vec(mesh.vertices[k+stride].pos)-pos;
                if (offset==count-1) return pos-Vec(mesh.vertices[k-stride].pos);
                auto& a=mesh.vertices[k-stride];
                auto& b=mesh.vertices[k+stride];
                return Vec(b.pos)-Vec(a.pos);
            };
            v.normal=unit(cross(tangent(1,i,cols),tangent(cols,j,rows)));
            if (j==rows-1 || i==cols-1) continue;
            auto* out=mesh.indices.data()+6*(j*(cols-1)+i);
            // Follow contours to keep narrow peaks connected.
            if (fabs(v.uv.x-mesh.vertices[l+1].uv.x) <
                fabs(mesh.vertices[k+1].uv.x-mesh.vertices[l].uv.x)) {
                out[0]=k; out[1]=k+1; out[2]=l+1;
                out[3]=k; out[4]=l+1; out[5]=l;
            } else {
                out[0]=k; out[1]=k+1; out[2]=l;
                out[3]=k+1; out[4]=l+1; out[5]=l;
            }
        }
    });

    // Bake short-range sky occlusion and the mean facing of neighbouring
    // sand into the spare terrain bytes. Read normals only after all workers
    // have completed them. Moving the sun needs no mesh or texture update.
    Vec east=chart.axes.local(site.x),south=chart.axes.local(site.z*-1.);
    parallel([&](int begin,int end) {
        for(int j=begin;j<end;++j) {
            double depth=depthAt(j);
            if(depth<286. || depth>881.) continue;
            int along=int(round(4./(depthAt(j+1)-depth)));
            int across=int(round(4./(lateral(cols/2+1,depth)-lateral(cols/2,depth))));
            for(int i=0;i<cols;++i) {
                auto& v=mesh.vertices[j*cols+i];
                Vec n=v.normal,root=v.pos,bounce{};
                double blocked=0.;
                for(int b=-1;b<=1;++b) for(int a=-1;a<=1;++a) {
                    if(!a && !b) continue;
                    double horizon=0.;
                    Vec face{};
                    for(int step : {1,3,7,13}) {
                        int row=j+step*b*along,col=i+step*a*across;
                        if(col<0 || col>=cols || row<0 || row>=rows) break;
                        const auto& w=mesh.vertices[row*cols+col];
                        Vec gap=Vec(w.pos)-root;
                        double d2=gap.length2();
                        double angle=dot(n,gap)/sqrt(.01+d2)/(1.+.00024*d2);
                        if(angle>horizon) {horizon=angle;face=w.normal;}
                    }
                    blocked+=horizon;
                    bounce=bounce+face*horizon;
                }
                bounce=bounce/std::max(.001,blocked);
                auto pack=[](double x){return uint32_t(.5+255.*std::clamp(x,0.,1.));};
                v.paint=pack(blocked*.34) | (pack(.5+.5*dot(bounce,east))<<8)
                        | (pack(.5+.5*dot(bounce,south))<<16);
            }
        }
    });
    return mesh;
}
