// Exercise the real lobby planes and controller events without an OpenXR
// runtime or a server. No input in this probe should initiate a connection.
{
    const auto options=vrOptions;
    vrOptions={};
    stereo={};
    snapYaw=view.yaw;
    presenting=ui.vrActive=true;
    releaseVR();
    auto aim=[&](int id) {
        preparePanels();
        ui.space.target=ui.vrTyping ? Pane::Keyboard : Pane::Lobby;
        auto pos=locate(id);
        auto point=ui.space[ui.space.target].point(GET_X_LPARAM(pos),GET_Y_LPARAM(pos));
        VrInput sample;
        sample.focused=sample.throttleActive=true;
        sample.aim={{},unit(vrAxes().local(point-camera().eye())),true};
        ui.vrPointer=false;
        return sample;
    };
    auto input=[&](VrInput sample) {
        vr=sample;
        trackHead(1./80.);
        if (ui.page!=Page::Welcome || connecting.valid() || net)
            throw std::runtime_error("VR lobby tried to connect without Continue");
    };
    auto trigger=[&](int id) {
        auto sample=aim(id);
        input(sample);
        if (ui.hover!=id) throw std::runtime_error("VR lobby missed button "+std::to_string(id));
        sample.throttle=.95; input(sample);
        sample.throttle=0.; input(sample);
    };
    auto held=aim(Connect);
    held.throttle=.95;
    auto idle=held;
    idle.throttle=0.;
    auto unavailable=idle;
    unavailable.throttleActive=false;
    input(unavailable);
    input(held);
    input(held);
    input(idle);
    unavailable=idle;
    unavailable.aim.tracked=false;
    input(unavailable);
    input(held);
    input(idle);
    trigger(Address);
    if (!ui.vrTyping || !ui.editing || !ui.selectAll || ui.address!="127.0.0.1:25565")
        throw std::runtime_error("VR did not select remembered address");
    auto type=[&](const std::string& value) {
        for (char c:value) trigger(VrKey+int(std::string(vrKeys).find(c)));
    };
    type("192.0.2.8:25565");
    if (ui.address!="192.0.2.8:25565") throw std::runtime_error("VR IPv4 input");
    trigger(VrDone);
    if (ui.vrTyping) throw std::runtime_error("VR address keyboard did not dismiss");
    trigger(Address);
    trigger(VrSpace); // End, preserving the selected value
    trigger(VrErase);
    type("3");
    if (ui.address!="192.0.2.8:25563") throw std::runtime_error("VR port correction");
    trigger(VrCaps); // Select all
    type("test-host.example");
    if (ui.address!="test-host.example") throw std::runtime_error("VR hostname replacement");
    trigger(VrClear);
    if (!ui.address.empty()) throw std::runtime_error("VR address clear");
    type("127.0.0.1:25565");
    keyDown(VK_RETURN);
    if (ui.vrTyping || ui.page!=Page::Welcome || connecting.valid() || net)
        throw std::runtime_error("VR keyboard Enter bypassed Continue");
    releaseVR();
    ui.space={};
    presenting=ui.vrActive=false;
    vrOptions=options;
    report<<"PASS: VR held-trigger guard, IP address, port, hostname and Done stay offline"<<std::endl;
}
