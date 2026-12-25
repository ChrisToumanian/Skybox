float swell(vec2 p){
    return .094*sin(dot(p,vec2(.74,.31))+phase*1.13)+.057*sin(dot(p,vec2(.49,-1.13))-phase*1.59)
           +.034*sin(dot(p,vec2(1.86,.88))+phase*1.87);
}
