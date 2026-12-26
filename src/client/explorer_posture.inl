// Ground-relative targets for the three resting animations. These are
// constraints for the same articulated traveler, including shoes, sleeves
// and equipment. Reversing the parameter reverses every contact in order.
struct GroundPose {
    Basis floor;
    bool kneel, bench;
    double benchHeight=.445;
    bool paddling=false;
    double stepOff=0.;
    double down, curl, crouch;
    Vec shift;
    static Vec blend(Vec a,Vec b,double t) {return a+(b-a)*t;}

    GroundPose(const Visitor& peer,Vec origin,Vec normal,Vec front,Vec seatOffset)
        : floor{origin,unit(cross(front,normal)),normal,{}},kneel(peer.posture==3),
          bench(peer.posture==1 && peer.bench) {
        floor.front=cross(normal,floor.right);
        if (bench) {
            // Use the seat surface as the common reference for hips, legs
            // and hands, independent of where the standing pose started.
            floor.origin=origin+seatOffset;
            stepOff=1.-smooth(.055,.36,dot(seatOffset,normal));
            // The floor of the canoe is shallow and narrows at the bow.
            // Draw the ankles in and raise the knees above the keel.
            paddling=peer.vehicleScale>0. && !peer.driving;
            if (paddling) benchHeight=peer.vehicleSeat==1 ? .145 : .246;
            // Rest soles on the floor for low cushions. Above a normal
            // chair height the feet should hang rather than stretch.
            else if (!peer.driving) benchHeight=std::clamp(dot(seatOffset,normal),.21,.472);
        }
        // Lie down via a supported low seat, rolling onto the right
        // shoulder only once the pelvis has reached the ground.
        down=peer.posture?smooth(0.,peer.posture==2?.56:1.,peer.restAmount):0.;
        curl=peer.posture==2?smooth(.485,1.,peer.restAmount):0.;
        crouch=4.*down*(1.-down);
    }

    void torso(Basis& body,double breath) {
        const Vec right=floor.right, up=floor.vertical, front=floor.front;
        double roll=1.529*curl;
        Vec across=right*cos(roll)-up*sin(roll);
        Vec vertical=up*cos(roll)+right*sin(roll);
        double lean=bench?.144:kneel?.194:.107-.081*curl;
        Vec spine=unit(blend(body.vertical,vertical+front*(lean-.013*breath),down)
                       +front*(crouch*(kneel?.225:.49)));
        Vec f=unit(cross(spine,blend(body.right,across,down)));
        Vec hinge=body.at(0,.928,0);
        if (bench) {
            shift=(floor.at(0,.12,0)-hinge)*down-front*(.099*crouch*(1.-stepOff));
        } else {
            Vec seat=kneel ? floor.at(.014,.491,-.127)
                           : floor.at(.018*curl,.162+.047*curl,-.162+.059*curl);
            shift=(seat-hinge)*down-front*(crouch*(kneel?.01:.099))+spine*(.003*breath*down);
        }
        body={hinge+shift-spine*.928,cross(f,spine),spine,f};
    }

    // The heel pivots onto the edge of the sole as the leg straightens.
    // The trailing boot of the kneeling figure rolls forward onto the toe.
    void boot(double s,Basis& foot,Vec& ankle,Vec& hip,Vec& pole,const Basis& body) const {
        Vec up=floor.vertical, front=floor.front, right=floor.right;
        bool raised=kneel ? s<0. : s>0.;
        double pitch=bench ? 0. : kneel ? (raised ? 0. : -1.445) : (raised ? .085 : .787);
        double yaw=(bench?.127:kneel?.078:.253)*s;
        Vec toes=front*cos(yaw)+right*sin(yaw);
        Vec wide=unit(cross(toes,up));
        Vec shaft=up*cos(pitch)+toes*(-sin(pitch));
        Vec target;
        if (bench) {
            target=paddling ? floor.at(.081*s,.092-benchHeight,.446+.012*s)
                            : floor.at(.128*s,.092-benchHeight,.479+.038*s);
        } else if(kneel) {
            target=raised ? floor.at(-.173,.092,.348) : floor.at(.145,.188,-.424);
        } else {
            target=raised ? floor.at(.194,.099,.359) : floor.at(-.243,.126,.568);
            // The lower leg lies long, the upper knee folds toward the
            // chest. Sweep the feet through an arc as the body rolls.
            Vec sleeping=s>0. ? floor.at(-.713,.065,-.082) : floor.at(-.604,.218,.046);
            target=blend(target,sleeping,curl)+front*(.7*curl*(1.-curl));
            wide=unit(blend(wide,up*(-1.),curl));
            shaft=unit(blend(shaft,unit(right+front*(s>0.?.491:.645)),curl));
        }
        wide=unit(blend(foot.right,wide,down));
        Vec facing=unit(cross(blend(foot.vertical,shaft,down),wide));
        shaft=cross(wide,facing);
        if (bench) {
            // When standing on the plank, swing the heels clear of its
            // edge before lowering them. Reverse that arc to stand up.
            double reach=mix(down,smooth(0.,.63,down),stepOff);
            double lower=mix(down,smooth(.49,1.,down),stepOff);
            double height=dot(target-ankle,up);
            ankle=blend(ankle,target,reach)+up*(height*(lower-reach)+.032*crouch);
        } else ankle=blend(ankle,target,down);
        double sole=.092*std::max(0.,dot(shaft,up))
                  +std::max(.083*dot(facing,up),-.172*dot(facing,up));
        double low=std::max(sole,.066*std::abs(dot(wide,up)));
        if (bench) low-=benchHeight;
        ankle=ankle+up*std::max(0.,low-dot(ankle-floor.origin,up));
        foot={ankle-shaft*.092+facing*.002,wide,shaft,facing};
        hip=blend(hip+shift,body.at(.093*s,.928,0),down);
        Vec guide=kneel?front+right*(.049*s)
                        : front+up*(.98*(1.-curl))+right*(.245*s*(1.-curl)+.12*curl);
        if (bench) guide=front+up*.83+right*(.075*s);
        pole=unit(blend(pole,guide,down));
    }

    // Orient a cross section along the actual leg when a knee is bent
    // past horizontal. A rounded two-segment bend keeps the fabric from
    // collapsing into an edge at the kneecap.
    Basis legRing(Vec center,double t,Vec ankle,Vec knee,Vec hip,Vec lateral,Vec up,Vec right) const {
        double q=std::clamp((t-.76)/.48,0.,1.);
        Vec shin=knee-ankle, thigh=hip-knee;
        if(q>0. && q<1.) {
            Vec curve=knee+(thigh*(q*q)-shin*((1.-q)*(1.-q)))*.24;
            center=blend(center,curve,down);
        }
        Vec along=unit(blend(up,unit(blend(shin,thigh,q)),down));
        // As the upper knee is drawn up the thigh points from the
        // knee toward the seat. Use the bend plane to avoid a flip.
        Vec normal=unit(cross(along,blend(right,lateral,down)));
        return {center,cross(normal,along),along,normal};
    }

    // Brace with the left hand when seated. The right forearm tucks
    // beneath the cheek in sleep and the upper hand settles in front.
    void arms(double s,Vec& shoulder,Vec& elbow,Vec& wrist,Vec& palm) const {
        Vec hand,bend;
        if (bench) {
            bend=floor.at(.234*s,.263,.029);
            hand=floor.at(.139*s,.208-.006*s,.252+.019*s);
            if (paddling) hand=hand+floor.vertical*(.445-benchHeight)*.6;
            palm=unit(floor.vertical*(.284-.026*s)-floor.front+floor.right*(.14*s));
        } else if (kneel) {
            if(s<0.) {
                bend=floor.at(-.241,.625,.032);
                hand=floor.at(-.146,.598,.258);
                palm=unit(floor.vertical*.32-floor.front+floor.right*(-.24));
            } else {
                bend=floor.at(.233,.616,-.153);
                hand=floor.at(.225,.397,-.022);
                palm=unit(floor.vertical-floor.front*.36);
            }
        } else {
            if (s>0.) {
                bend=floor.at(.271,.404,.123);
                hand=floor.at(.207,.48,.344);
                palm=unit(floor.vertical*.86-floor.front+floor.right*.47);
                bend=blend(bend,floor.at(.594,.068,.15),curl);
                hand=blend(hand,floor.at(.714,.106,-.059),curl);
                palm=unit(blend(palm,floor.right*(-1.)+floor.front*.28,curl));
            } else {
                bend=floor.at(-.261,.322,-.205);
                hand=floor.at(-.338,.081,-.166);
                palm=unit(floor.vertical*.254-floor.front+floor.right*.386);
                bend=blend(bend,floor.at(.313,.371,.224),curl);
                hand=blend(hand,floor.at(.158,.173,.197),curl);
                palm=unit(blend(palm,floor.vertical*.65+floor.right+floor.front*.217,curl));
            }
        }
        Vec target=blend(wrist,hand,down)+floor.front*(.252*crouch);
        Vec hinge=blend(elbow,bend,down)+floor.front*(.082*crouch);
        Vec line=unit(target-shoulder);
        double length=std::clamp((target-shoulder).length(),.135,.539);
        Vec outward=hinge-shoulder+floor.right*(.043*s*(1.-curl));
        Vec plane=unit(outward-line*dot(line,outward));
        double along=.5*(length+(.29*.29-.251*.251)/length);
        Vec guide=shoulder+line*along+plane*sqrt(std::max(0.,.29*.29-along*along));
        elbow=blend(hinge,guide,.88*down);
        wrist=blend(target,shoulder+line*length,down);
    }

    // Slightly compress a cloth fold or a lug of the boot where it
    // bears on the ground. Never alter terrain or collision geometry.
    void compress(Mesh& mesh,size_t first) const {
        double load=smooth(0.,.25,down);
        for(size_t i=first;i<mesh.vertices.size();++i) {
            auto& vertex=mesh.vertices[i];
            Vec p=vertex.pos;
            double gap=dot(p-floor.origin,floor.vertical);
            if (bench) {
                // Compress the jacket at the seat, leaving the shins
                // and boots in front of the edge free to hang below it.
                double edge=dot(p-floor.origin,floor.front);
                double contact=smooth(.68,.98,down)*(1.-smooth(.204,.244,edge));
                gap+=benchHeight*(1.-contact);
            }
            if(gap<.001) vertex.pos=p+floor.vertical*((.001-gap)*load);
        }
    }
};
