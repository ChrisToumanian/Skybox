// Independent model review using actual server payloads, before UI/icon
// processing. Every import traverses the live mesh decoder and material code.
if (std::ifstream db{folder/"collection.plan"}; db) {
    int count=0,edge=0;
    if (!(db>>count>>edge) || count<2 || count>materialCount-6 || edge<128 || edge>864)
        throw std::runtime_error("Invalid collection");
    win.w=win.h=edge;
    ui.aa=2;
    planet=Planet{};
    planet.dayMinutes=0;
    planet.weather=1;
    view={};
    view.studio=true;
    auto site=destination(planet,Region::Meadow).axes;
    Vec base=surface(planet,site.y)+site.y*24.;
    view.body={site,base};
    localSky(14.5);
    renderer->reset(planet,view.body,{});
    auto photograph=[&](int slot,const std::string& id) {
        auto bounds=Block{1,base,site,1.,slot*2}.halfExtents();
        double angle=bounds.z<bounds.x*.41?.33:.69;
        auto axes=rigAxes(site,angle);
        Block sampleBlock{uint32_t(slot+1),base,axes,1.,slot*2};
        blocks={sampleBlock};
        auto r=sampleBlock.halfExtents();
        double w=r.x*cos(angle)+r.z*sin(angle), depth=r.x*sin(angle)+r.z*cos(angle);
        double tilt=r.y<.19*depth?.72:.226;
        double height=r.y*cos(tilt)+depth*sin(tilt);
        view.lens=.239/viewScale;
        view.pitch=-tilt;
        double distance=std::max(w,height)*4.89+depth*.51;
        view.body.foot=base-site.y*1.68-site.forward(0.,-tilt)*distance;
        view.seconds+=tick;
        renderer->changed(blocks);
        draw();
        capture(id);
    };
    if(std::ifstream potFile(folder/"pot.visual");potFile) {
        Vec p;
        renderer->model.clear();
        while(renderer->model.size()<12288 && potFile>>p.x>>p.y>>p.z) renderer->model.push_back(p);
        if(renderer->model.empty() || renderer->model.size()%3) throw std::runtime_error("Invalid planter");
        renderer->reloadModels(planet,{});
        const char* names[]={"concrete","travertine","wood","lamp","pot","tile"};
        for(int k=0;k<6;++k) photograph(k,std::string("blocks.")+names[k]);
    }
    for(int slot=6;slot<count+6;++slot) {
        auto& a=assets[slot];
        std::string id;
        if (!(db>>id>>a.kind>>a.half>>a.color) || !std::getline(db>>std::ws,a.name)
            || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")!=std::string::npos
            || id.size()>96 || a.kind<1 || a.kind>show::Camera || a.half.x<=0 || a.half.y<=0 ||
            a.half.z<=0 || !(a.half.length()<256.)) throw std::runtime_error("Invalid collection model");
        std::ifstream file(folder/(id+".visual"),std::ios::binary);
        a.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(file),{}));
        if (!a.ready) throw std::runtime_error("Unable to preview "+id);
        photograph(slot,id);
    }
    return;
}
