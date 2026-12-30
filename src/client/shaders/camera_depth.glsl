// Camera passes share a finite frustum. In zero-to-one clip space compute
// reversed depth directly so the far end never subtracts from a rounded 1.
const float cameraNear=.055;
uniform float cameraFar;
float cameraClipZ(float z){
#ifdef REVERSED_Z
    return cameraNear*(cameraFar-z)/(cameraFar-cameraNear);
#else
    return ((cameraFar+cameraNear)*z-2.*cameraNear*cameraFar)/(cameraFar-cameraNear);
#endif
}
float cameraDistance(float d){
    float end=cameraNear/cameraFar;
#ifdef REVERSED_Z
    return cameraNear/(end+d*(1.-end));
#else
    return cameraNear/(1.-d*(1.-end));
#endif
}
bool depthCloser(float a,float b){
#ifdef REVERSED_Z
    return a>b;
#else
    return a<b;
#endif
}
