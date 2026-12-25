// The collision capsule stays upright. Rotate the fitted clothes, pack
// and limb anchors together about the shoulders, close to the waterline.
struct SwimPose {
    double amount, dive=0., drive=0., phase=0., lean=0., roll=0.;
    Basis level;

    SwimPose(const Visitor& peer,Vec origin,Vec right,Vec up,Vec front)
        : amount(std::clamp(peer.swim,0.,1.)), level{origin,right,up,front} {
        if (amount==0.) return;
        dive=smooth(1.33,1.86,peer.waterDepth);
        phase=peer.stroke;
        drive=smooth(.02,.92,peer.movement);
        const double pitch=std::clamp(peer.swimPitch,-.85,.89);
        const double afloat=mix(.18,1.15,drive)+.042*sin(2.*phase);
        const double submerged=mix(.87,1.49,drive)-pitch+.046*sin(phase);
        lean=mix(afloat,submerged,dive);
        roll=mix(.061,.299-.223*dive,drive)*sin(phase+.31);
    }

    void torso(Basis& body) const {
        Vec up=level.vertical, front=level.front;
        Vec spine=unit(GroundPose::blend(body.vertical,up*cos(lean)+front*sin(lean),amount));
        Vec across=level.right*cos(roll)+cross(spine,level.right)*sin(roll);
        Vec normal=unit(cross(spine,GroundPose::blend(body.right,across,amount)));
        // Lift for the catch and sink on the pull, then let the whole
        // body follow the dive instead of planting the feet on the floor.
        double heave=.025*mix(sin(phase-.54),sin(2.*phase-.54),drive);
        double height=mix(1.236+.039*drive+heave,1.027+.23*cos(lean)+.018*sin(phase),dive);
        Vec shoulder=level.at(.031*sin(phase),height,.237*sin(lean));
        Vec pivot=GroundPose::blend(body.at(0,1.337,0),shoulder,amount);
        body={pivot-spine*1.337,cross(normal,spine),spine,normal};
    }

    void boot(double s,Basis& foot,Vec& ankle,Vec& hip,Vec& pole,const Basis& body) const {
        // Circle the feet in opposing directions while treading water.
        // At speed use a flutter kick with a lag from knee to instep.
        Vec out=body.right*s, spine=body.vertical, front=body.front;
        double beat=s*sin(phase), lift=s*cos(phase);
        double kick=s*sin(3.*phase-.52), flex=s*cos(3.*phase-.89);
        Vec tread=out*(.148+.097*beat)+front*(.078+.179*lift)-spine*(.585-.094*beat);
        Vec flutter=unit(out*.028+front*(.21*kick-.064)-spine)*(.807+.023*flex);
        Vec reach=GroundPose::blend(tread,flutter,drive);
        Vec rest=ankle-hip;
        hip=GroundPose::blend(hip,body.at(s*.093,.928,0),amount);
        ankle=hip+unit(GroundPose::blend(unit(rest),unit(reach),amount))
                  *mix(rest.length(),reach.length(),amount);
        pole=unit(GroundPose::blend(pole,front+out*mix(.65,.103,drive),amount));

        double point=mix(.57+.15*lift,.94-.18*kick+.09*flex,drive);
        Vec shaft=GroundPose::blend(foot.vertical,spine*cos(point)+front*sin(point),amount);
        Vec across=unit(GroundPose::blend(foot.right,body.right-front*(s*.11),amount));
        Vec facing=unit(cross(shaft,across));
        shaft=cross(across,facing);
        foot={ankle-shaft*.092+facing*.002,across,shaft,facing};
    }

    // Local directions of upper arm and forearm. Interpolate periodically
    // through reach, catch, pull, exit and high-elbow recovery. Normalize
    // *after* interpolation to keep each bone the same length.
    struct Stroke { Vec arm, forearm; };
    static Stroke crawl(double angle) {
        static constexpr Stroke key[]={
            {{.23,.91,.34},{-.12,.86,.5}},
            {{.42,.74,.52},{-.22,.33,.91}},
            {{.52,.27,.8},{-.39,-.34,.85}},
            {{.53,-.59,.61},{-.42,-.68,.62}},
            {{.39,-.92,.06},{-.26,-.96,.01}},
            {{.66,-.56,-.51},{.29,-.31,.91}},
            {{.92,.12,-.35},{.07,.58,.81}},
            {{.55,.81,.16},{-.27,.81,.56}}
        };
        double step=angle*(8./tau);
        int k=int(floor(step))&7;
        double t=step-floor(step);
        auto spline=[&](Vec Stroke::*member) {
            Vec a=key[(k+7)&7].*member, b=key[k].*member;
            Vec c=key[(k+1)&7].*member, d=key[(k+2)&7].*member;
            Vec v=(c-a)*.5, w=(d-b)*.5;
            return b+(c-b)*smooth(0.,1.,t)+(v*(1.-t)-w*t)*(t*(1.-t));
        };
        return {spline(&Stroke::arm),spline(&Stroke::forearm)};
    }

    void arms(double s,const Basis& body,Vec shoulder,Vec& elbow,Vec& wrist) const {
        // Underwater, fold both arms under the chest, shoot the hands
        // forward together and glide. No recovery above the water here.
        double stroke=phase-.54*sin(phase);
        double spread=sin(stroke), reach=cos(stroke);
        Stroke pull{{.63+.36*spread,.27+.79*reach,.22+.24*reach},
                    {-.29+.37*spread,.63+.38*reach-.46*spread,.41+.44*spread}};
        Stroke strokeArm=crawl(phase+(s<0. ? tau*.5 : 0.));
        double sweep=sin(phase+s*.19);
        auto direction=[&](Vec original,Vec idle,Vec surface,Vec deep){
            Vec active=GroundPose::blend(surface,deep,dive);
            Vec local=GroundPose::blend(idle,active,drive);
            Vec world=body.right*(s*local.x)+body.vertical*local.y+body.front*local.z;
            return unit(GroundPose::blend(unit(original),unit(world),amount));
        };
        Vec upper=direction(elbow-shoulder,{.79+.16*sweep,-.56+.12*sweep,.22},
                             strokeArm.arm,pull.arm);
        Vec lower=direction(wrist-elbow,{.62*sweep,.23+.19*cos(phase),.87},
                             strokeArm.forearm,pull.forearm);
        elbow=shoulder+upper*.29;
        wrist=elbow+lower*.251;
    }

    void head(Vec& vertical,Vec& right,Vec& front,Vec look) const {
        // Stabilize the gaze against shoulder roll and lift the chin on
        // the surface. explorerHead adds the player's own look pitch.
        double pitch=atan(std::clamp(dot(look,level.vertical),-.52,.48));
        double tilt=mix(.12*drive,lean-.81,dive)+.64*pitch;
        Vec axis=level.vertical*cos(tilt)+level.front*sin(tilt);
        vertical=unit(GroundPose::blend(vertical,axis-level.right*(.24*roll),amount));
        front=unit(cross(vertical,right));
        right=cross(front,vertical);
    }
};
