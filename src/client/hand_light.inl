// The socket, glass and projected beam all share this local frame. The
// flashlight is carried palm-up, with four fingers wrapped under the barrel.
HandLight torchGrip(Tailoring& model, const Visitor& peer, Vec wrist, Vec right, Vec aim) {
    const bool gloves=peer.outfit&8;
    const Vec grip=gloves ? fabric(peer.wardrobe,cloth::Gloves,{.175,.162,.171}) : Vec{.895,.568,.409};
    const Vec gunmetal{.171,.207,.217}, enamel{.218,.31,.32}, brass{.874,.585,.254};
    Vec up=unit(cross(right,aim));
    right=cross(aim,up);
    Vec center=wrist+aim*.071+up*.026-right*.01;
    Basis hand{center,right,up,aim}, tube{center,right,aim,up*(-1.)};
    double take=smooth(.235,.335,peer.drawLight);
    double intensity=peer.lightOn ? smooth(.48,.67,peer.drawLight) : 0.;
    model.material=gloves ? 3 : 4;
    model.form(tube,grip,{{-.101,.024,.022,.028,.01,.66},{-.078,.035,.035,.027,.012},
        {-.055,.039,.035,.022,.013},{-.027,.034,.033,.022,.017},
        {.011,.028,.03,.023,.022},{.037,.023,.023,.022,.02},{.041,.009,.009,.022,.015}},16,.07);
    for (int j=0; j<4; ++j) {
        double z=.032-.0215*j, r=.0125-.00092*j;
        model.cord(grip,aim,{{hand.at(.029,-.025,z),r*1.1},{hand.at(.017,-.042,z),r*1.18},
            {hand.at(-.009,-.045,z),r},{hand.at(-.028,-.032,z),r*1.03},
            {hand.at(-.032,-.012,z),r},{hand.at(-.028,.003-.004*j,z),r*.81},
            {hand.at(-.025,.006-.004*j,z),r*.42}},8);
    }
    model.cord(grip,right,{{hand.at(.025,-.014,-.048),.021},
        {hand.at(.034,.002,-.023),.018},{hand.at(.029,.016,.006),.015},
        {hand.at(.016,.026,.028),.013},{hand.at(.009,.026,.036),.006}},12);
    if (gloves) {
        model.material=2;
        model.form(tube,grip*1.29,{{-.11,.033,.031,.027,.01,.65},{-.091,.039,.034,.027,.01},
            {-.079,.037,.033,.027,.01},{-.078,.033,.029,.027,.01,.69}},12);
    }
    if (take<=0.) return {};
    model.section(cloth::Count);
    // Reveal the short torch from the grip while the hand is at the hip.
    // The barrel is knurled at the pommel with a brass collar at the bezel.
    Basis core=tube;
    core.origin=center-aim*(.085*(1.-take));
    auto turn=[&](Vec dye,int tag,std::initializer_list<Slice> profile,int sides=24) {
        model.material=tag;
        auto band=profile.begin();
        model.sweep(dye,model.detail ? sides : 8,int(profile.size()),.164,[&](int j,double& y){
            y=band[j].y*take;
            double radius=band[j].width*take;
            return [&,radius,y](double a,double b,double&,Vec&){
                return core.at(radius*a,y,radius*b);
            };
        });
    };
    turn(gunmetal,6,{{-.081,.0002,0},{-.081,.017,0},{-.079,.0215,0},{-.071,.022,0},
        {-.067,.02,0},{-.062,.022,0},{-.051,.022,0},{-.05,.019,0},{.051,.019,0},
        {.055,.024,0},{.069,.024,0},{.094,.034,0},{.119,.034,0},{.123,.032,0},
        {.123,.028,0},{.118,.026,0}});
    turn(enamel,6,{{.054,.024,0},{.06,.026,0},{.069,.026,0},{.087,.035,0},
        {.091,.035,0},{.093,.033,0},{.095,.035,0},{.102,.035,0},{.104,.032,0}});
    turn(brass,6,{{.104,.034,0},{.106,.035,0},{.112,.035,0},{.114,.034,0}});
    turn(brass,6,{{-.068,.021,0},{-.066,.0225,0},{-.064,.0225,0},{-.063,.021,0}});
    turn({.47,.55,.57},6,{{.12,.028,0},{.112,.026,0},{.101,.011,0}});
    turn(Vec{.26,.31,.32}+Vec{.736,.684,.66}*intensity,8,{{.12,.026,0},{.121,.017,0},{.122,.0001,0}});
    if (model.detail && take>.95) {
        model.material=3;
        model.form(hand.shifted(0,.023,.052),gunmetal,{{0,.009,.009},{.004,.008,.008},{.005,.001,.001}},12);
    }
    return {core.at(0,.124,0),aim,intensity};
}
