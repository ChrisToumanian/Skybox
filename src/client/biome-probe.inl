// Exercise a freshly staged world using BiomeTests' saved route.
if (fs::exists(folder/"biomes.probe")) {
    if (!styleCapable || !planet.climate) throw std::runtime_error("Missing climate or appearance support");
    const bool allBiomes=fs::exists(folder/"relief.plan");
    if (allBiomes && (!planet.basin || planet.regional)) throw std::runtime_error("Expected global relief");
    waitFor([&]{return ui.travelPins.size()>=(allBiomes?habitatCount:11) && ui.sharedSpawn;});
    report<<"Loaded "<<planet.foliageRules.size()<<" growth rules"<<std::endl;
    ui.aa=2;
    auto daylight=[&] {
        planet.dayMinutes=0;
        planet.weather=1;
        planet.hour=wrapHour(9.3+atan2(view.body.foot.z,view.body.foot.x)/solarRad);
        renderer->environment(planet);
    };
    auto warm=[&] {
        daylight();
        for (int i=0;i<48;i++) {
            network();
            simulate(tick);
            if (i%2==0) frame();
            Sleep(10);
        }
    };
    warm();
    keyDown('P');
    mouseClick(TypeChoice);
    mouseClick(SkinChoice+4);
    mouseClick(HairChoice+1);
    capture("player-1");
    ui.look={};
    loadProfile();
    if (ui.look.bodyType!=1 || ui.look.skinTone!=4 || ui.look.hairColor!=1)
        throw std::runtime_error("Appearance profile reset");
    mouseClick(TypeChoice+1);
    mouseClick(SkinChoice);
    mouseClick(HairChoice+4);
    capture("player-2");
    mouseClick(HairChoice);
    keyDown('P');
    keyDown('M');
    waitFor([&]{frame();return !renderer->ui.atlas.pixels.empty() && !renderer->ui.pendingDetail.valid();},25.);
    capture("map");
    keyDown('M');
    for (int i=allBiomes ? 0 : int(Habitat::Snow);i<habitatCount;++i) {
        if (!allBiomes && i==int(Habitat::Jungle)) continue;
        std::string name=i==int(Habitat::Snow)?"High Peaks":habitatNames[i];
        ui.message.clear();
        keyDown(VK_RETURN);
        for (char c:std::string("/tp ")+name) character(c);
        keyDown(VK_RETURN);
        waitFor([&]{return ui.message==name && regionReady && localModelsReady();},20.);
        if(allBiomes) view.pitch=-.135;
        warm();
        if(allBiomes) waitFor([&]{network();frame();return renderer->landscapeReady();},20.);
        auto here=sample(planet,unit(view.body.foot));
        report<<name<<" height "<<here.height<<" m, habitat "<<habitatNames[int(habitatOf(here))]<<std::endl;
        if (int(habitatOf(here))!=i) throw std::runtime_error("Wrong biome at "+name);
        ui.message.clear();
        capture(name);
        if (fs::exists(folder/"benchmark.plan")) {
            waitFor([&]{network();frame();return renderer->landscapeReady();},20.);
            const int featured=23+i-int(Habitat::Tundra);
            int count=0;
            for (const auto& entry:wildlife.animals)
                if (wildlife.models.at(entry.second.type).kind==featured) ++count;
            if (i>=int(Habitat::Tundra)) report<<"Local signature animals "<<count<<"   ";
            std::array<double,60> ms{};
            const double yaw=view.yaw;
            double total=0.;
            for (size_t k=0;k<ms.size();++k) {
                const double start=now();
                network();
                view.yaw=yaw+.18*sin(6.283185307*k/ms.size());
                simulate(tick);
                frame();
                ms[k]=(now()-start)*1000.;
                total+=ms[k];
            }
            std::sort(ms.begin(),ms.end());
            report<<win.w<<"x"<<win.h<<" mean "<<total/ms.size()<<" ms, p95 "<<ms[56]<<" ms"<<std::endl;
            view.yaw=yaw;
        }
        if (fs::exists(folder/"angles.plan")) {
            for (int turn=1;turn<=3;++turn) {
                view.yaw+=1.57079632679;
                updateCamera(.5);
                for(int j=0;j<6;++j) {network();simulate(tick);frame();}
                capture(name+"-"+std::to_string(turn));
            }
        }
    }
    report<<(allBiomes ? "PASS: all relief habitats" : "PASS: map, styles, all ten biomes and a high summit")<<std::endl;
    return;
}
