// Offline contact sheets. The slot numbers below refer only to the fixed
// order in tools/catalog.py. No changes to the server's stored material IDs.
if (std::ifstream db{folder/"catalog.plan"}; db) {
    ui.aa=2;
    win.w=win.h=960;
    planet=Planet{};
    planet.dayMinutes=0;
    planet.weather=1;
    view.seconds=.16;
    view.cameraOffset={};
    for(int s=6;s<=70;s++){
        if(s==26)continue;
        auto& a=assets[s];
        if(!(db>>a.kind>>a.half>>a.color) || a.kind<1 || a.kind>18 ||
           !(a.half.x>0 && a.half.y>0 && a.half.z>0 && a.half.length()<80))
            throw std::runtime_error("Invalid catalog dimensions");
        std::ifstream stream(folder / (std::to_string(s)+".visual"),std::ios::binary);
        a.ready=renderer->furniture.load(s,std::string(std::istreambuf_iterator<char>(stream),{}));
        if(!a.ready) throw std::runtime_error("Invalid catalog model "+std::to_string(s));
    }
    Vec pt;
    renderer->model.clear();
    while(renderer->model.size()<12288 && db>>pt.x>>pt.y>>pt.z) renderer->model.push_back(pt);
    if(renderer->model.empty() || renderer->model.size()%3) throw std::runtime_error("Missing pot");
    Frame site;
    Vec base;
    std::string alt;
    auto setup=[&](Vec axis,double heading,double lift){
        axis=unit(axis);
        site=orient(axis,cross(northFrame(axis).forward(heading),axis));
        base=surface(planet,axis)+axis*lift;
        view.body={site,base};
        blocks.clear();
        renderer->reset(planet,view.body,blocks);
    };
    auto obj=[&](int slot,Vec x,double angle=0.,Vec stretch={1,1,1},unsigned stain=0) {
        Block item{uint32_t(blocks.size()+1),base+site.world(x),site,1.,slot*2,stain,stretch};
        blocks.push_back(transformed(item,{},angle));
    };
    auto photo=[&](std::string name, Vec eye, Vec aim, double hour) {
        Vec ray=unit(aim-eye);
        view.body.foot=base+site.world(eye)-site.y*1.68;
        view.yaw=atan2(ray.x,-ray.z);
        view.pitch=asin(ray.y);
        planet.hour=wrapHour(hour+atan2(view.body.foot.z,view.body.foot.x)/solarRad);
        renderer->environment(planet);
        renderer->changed(blocks);
        draw();
        capture(name);
        blocks.clear();
    };

    auto island=destination(planet,Region::Island,1);
    setup(unit(island.axes.y*planet.radius - island.axes.z*12.),.34,.012);
    const auto still=[&](const char* title,double width,double cy,double slope=.30){

        auto group=blocks;
        for(bool white:{true,false}) {
            view.studio=white;
            view.lens=white ? .238/viewScale : 1.;
            blocks=group;
            if(!white && blocks[0].finish/2 < 27 && blocks[0].finish/2 != 19)
                obj(2,{0,-.51,-.24},0.,{7.,1.02,5.},woodPaint(5));
            alt=white ? "-set":"-scene";
            double radius=width*(white?1.:1.19)/(white?.476:1.232);
            photo(std::string(title)+alt,{0,cy+radius*sin(slope),radius*cos(slope)},{0,cy,0},white?10.4:(blocks[0].finish==60?8.2:10.15));
        }
    };
    auto sprout=[&](int slot,double x,double z,double height,double ang=.2){
        double scale=height/(assets[slot].half.y*2.);
        obj(slot,{x,height/2.-.018,z},ang);
        blocks.back().size=scale;
    };
    // Place a marine.plan marker beside catalog.plan to photograph the two
    // aquatic species individually, plus the set. Keep natural growth behind
    // the subjects without allowing a tall ribbon to obscure the lens.
    if (fs::exists(folder/"marine.plan")) {
        for (double z=6.;z<700.;z+=.75) {
            Vec n=unit(island.axes.y*planet.radius-island.axes.z*z);
            double h=sample(planet,n).height;
            if (h> -3.4 || h< -6.8) continue;
            Frame f=northFrame(n);
            if (fabs(sample(planet,unit(n*planet.radius+f.x)).height-h)>.07 ||
                fabs(sample(planet,unit(n*planet.radius+f.z)).height-h)>.07) continue;
            setup(n,.45,.012);
            break;
        }
        if (base.length()>=planet.radius-3.) throw std::runtime_error("No shallow marine shelf");
        auto garden=buildLandscape(planet,{site,base},{});
        for (const auto& patch:garden.plants) {
            Vec p=garden.terrain.vertices[garden.terrain.indices[patch.first]].pos;
            if (fabs(p.x)<1.85 && p.z> -1.45 && p.z<3.2) renderer->removePlant(patch.id,true);
        }
        sprout(63,-.415,.12,.57);sprout(69,-.025,-.13,1.19);sprout(70,.395,.09,.8);
        still("water-wetlands-pack",2.09,.52,.19);
        win.w=1600;win.h=900;
        sprout(69,0.,0.,.92,-.63);
        still("kelp",1.20,.42,.117);
        sprout(70,0.,0.,.62,.35);
        still("seagrass",.855,.275,.162);
        return;
    }
    sprout(31,0.,-.9,5.25,-.2);
    sprout(36,1.75,-.15,3.8);
    sprout(28,-1.46,-.9,2.85);
    sprout(35,-1.44,.9,2.03);
    sprout(51,.46,1.13,1.56);
    sprout(52,-.47,1.72,1.17);
    sprout(57,1.6,1.76,1.02);
    sprout(58,-1.32,1.76,.87);
    still("jungle-foliage-starter-pack",7.15,2.25,.19);
    setup(destination(planet,Region::Forest).axes.y,.43,.012);
    for(auto tree : std::vector<std::array<double,4>>{
        {32,0,-1.8,6.95},{27,1.29,-.8,5.85},{37,-1.76,-1.4,5.74},{29,-2.46,.48,3.02},
        {42,2.14,.74,3.38},{40,-1.04,-.12,3.58},{41,.85,1.02,2.93},{39,-.24,.4,4.3},
        {38,2.18,-1.55,4.54},{53,-.81,1.77,1.81},{49,.12,2.32,1.15},{50,1.21,2.41,1.12}})
        sprout(int(tree[0]),tree[1],tree[2],tree[3]);
    still("woodland-foliage-pack",9.45,2.98,.25);
    planet.seed=973121;
    setup(unit({.6740821018803,-.3124075088254,.6693391280615}),.84,.015);
    sprout(30,-.52,-.80,3.92); sprout(54,1.03,.71,1.6); sprout(56,-1.04,1.10,.85);
    sprout(43,-.14,1.23,.8); sprout(33,1.79,-1.,2.33); sprout(55,1.63,1.23,.93);
    sprout(44,-1.32,.14,1.75); sprout(61,.68,1.6,.53); sprout(34,-1.44,-1.1,2.51);
    sprout(59,-1.85,.58,.67); sprout(60,.6,-.03,1.06); sprout(46,-.69,1.68,.85);
    still("desert-foliage-pack",6.94,1.69,.22);
    planet.seed=3081991;
    setup(destination(planet,Region::Meadow).axes.y,4.15,.012);
    int meadow[]={47,45,66,48,65,67,68,62,64};
    double meadowX[]={-.18,.3,-.57,.24,-.06,.56,-.27,-.64,.64};
    for(int i=0;i<9;i++) sprout(meadow[i],meadowX[i],i==0?-.42:i<4?-.06:i<7?.37:-.32,i==0?1.36:i<4?.98:i<7?.66:.80);
    still("meadow-foliage-pack",2.83,.61,.25);
    for(int z=0;z<310;z++){
        Vec n=unit(island.axes.y*planet.radius-island.axes.z*double(z));
        if(sample(planet,n).height<-2.45){setup(n,.45,.012);break;}
    }
    sprout(63,-.38,.12,.61);sprout(69,0,-.13,1.19);sprout(70,.34,.09,.7);
    still("water-wetlands-pack",2.42,.48);
    setup(unit(island.axes.y*planet.radius - island.axes.z*10.),.34,.54);
    obj(2,{-.55,.34,-.24},.42,{.68,.68,.68},10);
    obj(13,{.19,.29,-.36},.42,{.65,.58,.68});
    obj(17,{.47,.81,-.29},.42,{.85,1.57,.11});
    for(int i=0;i<4;i++){
        const double y=assets[22+i].half.y;
        obj(22+i,{.12*i-.24,y+.033,.92-.238*i},1.84,{1.36,1.55,.91},10+i);
    }
    still("wood-timber-pack",3.05,.59,.45);
    setup(unit(island.axes.y*planet.radius - island.axes.z*17.),.34,.042);
    obj(19,{0,.53,0},.62);
    obj(20,{.73,1.19,.52},.62);
    obj(20,{-.73,1.19,-.52},.62);
    for(double dx:{-.92,.92})for(double dz:{-.86,.86})
        obj(21,{dx*cos(.62)-dz*sin(.62),.24,dz*cos(.62)+dx*sin(.62)},.62,{1,.72,1});
    still("wooden-bridge-pack",4.16,.63,.43);
    setup(unit(island.axes.y*planet.radius - island.axes.z*10.),.34,.62);
    obj(18,{0,.24,0},.48);
    still("rustic-bench",2.44,.29,.39);
    for(int i=0;i<6;i++) {
        double x=(i%3-1)*.96,z=i<3?-.49:.51;
        double h=i<3?(i==1?1.77:1.34):.78;
        obj(i<5?8+i:16,{x*cos(.34)-z*sin(.34),h/2.,x*sin(.34)+z*cos(.34)},.34,{.93,h,.94});
    }
    still("masonry-tile-pack",4.14,.76,.46);
    obj(14,{.52,.5,.18},.37);
    obj(15,{-.51,.675,-.23},.37,{1,1.35,1});
    still("metal-finishes-pack",2.83,.65,.39);
    obj(7,{0,.4162,0},.42);
    obj(6,{0,1.1557,0},.42);
    still("home-decorations-pack",2.1,.75,.21);
    obj(0,{-.54,.65,-.61},.29,{1,1.3,1});
    obj(2,{.54,.83,-.27},.29,{1,1.66,1},10);
    obj(1,{-.88,.39,.45},.29,{1,.78,1});
    obj(5,{.23,.50,.82},.29);
    obj(3,{.54,2.16,-.27},.29);
    obj(4,{-.54,1.80,-.61},.29);
    still("building-basics",3.85,1.08,.39);
    return;
}
