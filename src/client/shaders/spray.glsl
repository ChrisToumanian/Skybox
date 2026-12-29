layout(location=0) in vec3 basePoint;
layout(location=1) in vec3 normalOrWidth;
layout(location=2) in vec3 rootMaterial;
layout(location=3) in vec3 rootUV;
layout(location=5) in vec3 rise;
layout(location=6) in vec3 tipMaterial;
layout(location=7) in vec3 cornerNormals[4];
uniform int instanced;

void expandSpray(out vec3 position,out vec3 normal,out vec3 material,out vec3 coords) {
    position=basePoint;
    normal=normalOrWidth;
    material=rootMaterial;
    coords=rootUV;
    if(instanced!=0) {
        int i=gl_VertexID;
        vec2 corner=vec2(i&1,i>>1);
        position+=normalOrWidth*corner.x+rise*corner.y;
        normal=cornerNormals[i];
        if(i>=2) material=tipMaterial;
        coords=vec3(rootUV.x+corner.x,corner.y,rootUV.z*corner.y);
    }
}
