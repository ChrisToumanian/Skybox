uniform vec3 windA,windB,windC;
float swell(vec2 p){
    vec3 sampleAt=vec3(p,1.);
    return .079*sin(dot(sampleAt,windA)+phase*1.13)+.048*sin(dot(sampleAt,windB)-phase*1.59)
           +.023*sin(dot(sampleAt,windC)+phase*1.87);
}
