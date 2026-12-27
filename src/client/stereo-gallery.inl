// Asymmetric display simulation. No runtime, skipped frames or display
// mirroring shortcuts. Read each of the actual GL textures back separately.
StereoFrame testFrame;
const bool workspaceShot=ui.mapOpen() && ui.catalog() && ui.settingsOpen();
testFrame.width=workspaceShot ? 2560 : 1344;
testFrame.height=1440;
testFrame.turn=view.yaw;
if (ui.vrActive) {
    testFrame.turn=snapYaw;
    testFrame.head=stereo.head;
}
GLuint fbo=0;
gl::GenFramebuffers(1,&fbo);
for (int side:{0,1}) {
    auto& e=testFrame.eyes[side];
    double sign=side*2.-1.;
    e.axes=testFrame.head.axes;
    e.offset=testFrame.head.offset+e.axes.x*(sign*.032);
    e.left=-1.018+sign*.068;
    e.right=1.018+sign*.068;
    e.top=1.062;
    e.bottom=-1.104;
    if (workspaceShot) {
        // Landscape mirror for the gallery, retaining the full grip bands.
        e.left=-1.32+sign*.068;
        e.right=1.24+sign*.068;
        e.top=.98;
        e.bottom=-.46;
    }
    glGenTextures(1,&e.texture);
    glBindTexture(GL_TEXTURE_2D,e.texture);
    glTexImage2D(GL_TEXTURE_2D,0,0x8C43,testFrame.width,testFrame.height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
}
// Use the live stereo path for projection as well as rendering. The
// renderer redraws the editor handles immediately before submitting.
const auto previousStereo=stereo;
const bool previouslyPresenting=presenting;
presenting=true;
stereo=testFrame;
capture("mirror");
stereo=previousStereo;
presenting=previouslyPresenting;
for(int side:{0,1}) {
    gl::BindFramebuffer(gl::framebuffer,fbo);
    auto& e=testFrame.eyes[side];
    gl::FramebufferTexture2D(gl::framebuffer,0x8CE0,GL_TEXTURE_2D,e.texture,0);
    renderer->ui.screenshot(testFrame.width,testFrame.height,folder/(side ? "right.png" : "left.png"));
    gl::BindFramebuffer(gl::framebuffer,0);
    glDeleteTextures(1,&e.texture);
}
gl::DeleteFramebuffers(1,&fbo);
if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("OpenGL stereo resolve failed");
