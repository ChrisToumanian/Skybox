"""Import the CC0 wildlife meshes from https://mint.gg/free-3d-models/<slug>.
Download https://mint.gg/free-3d-models/download/<slug>.glb for each slug
in the second column below. Use Blender 3.1 with --background --factory-startup
--disable-autoexec --python tools/biome_animals.py -- <source directory>.
"""
from pathlib import Path
from math import sin, cos
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wildlife import convert, smooth

# Server pack, GLB slug, adult crown height (m), limb split, shoulder, neck, tail.
# The arctic fox original is seated. Reduce and reshape the standing arctic
# canid instead so all four limbs are independently animatable.
rigs = [
    ('arctic-fox','arctic-wolf',.443,.502,.55,.72,.217),
    ('moose','moose',2.69,.335,.54,.715,.014),
    ('bactrian-camel','bactrian-camel',2.26,.341,.581,.695,.068),
    ('saiga-antelope','saiga-antelope',1.127,.342,.62,.73,.046),
    ('wild-boar','wild-boar',1.045,.385,.533,.702,.092),
    ('zebra','zebra',1.975,.385,.58,.679,.078),
    ('jaguar','jaguar',.906,.45,.521,.742,.136),
    ('fishing-cat','fishing-cat',.482,.447,.54,.753,.191),
    ('red-panda','red-panda',.446,.564,.441,.734,.347),
    ('polar-bear','polar-bear',1.54,.328,.508,.726,0.),
]


def sculpt(mesh,rig,bounds):
    name=rig[0]
    low,high,back,nose=bounds
    size=high-low
    for pt in mesh.vertices:
        x,y,z=pt.co
        h=(z-low)/size
        p=(-y-back)/(nose-back)
        withers=smooth(.33,.58,p)*smooth(.79,.652,p)*smooth(.49,.83,h)
        paw=smooth(.155,.04,h)*smooth(.015,.066,abs(x)/size)
        if name=='arctic-fox':
            # Fuller winter ruff, compact ears and shins, broad brush taper.
            plume=smooth(.258,.105,p)
            crown=smooth(.884,.996,h)
            x*=1.+.22*plume+.125*withers+.116*smooth(.703,.887,p)+.082*paw
            z+=size*(.034*plume-.071*smooth(.02,.34,h)-.021*crown+.015*withers)
            y+=size*(.083*plume+.038*smooth(.89,1.,p))
        elif name=='moose':
            # Broad hump, deeper dewlap and prominent muzzle. Keep the
            # tines on a single head bone instead of distorting the rack.
            z+=size*(.028*withers-.014*smooth(.822,.915,p)*smooth(.62,.51,h))
            x*=1.+.046*withers+.054*smooth(.916,1.,p)
        elif name=='bactrian-camel':
            mane=smooth(.597,.742,p)*smooth(.938,.86,p)
            x*=1.+.059*mane+.049*paw
            z+=size*(.05*min(1.,mane*2)*smooth(.361,.883,h)-.035*smooth(.79,.995,h)*smooth(.661,.561,p))
        elif name=='saiga-antelope':
            # Deep, rounded nasal chamber above a narrower, pendant tip.
            # Scale from the bridge instead of inflating the entire head.
            muzzle=smooth(.892,1.,p)
            chamber=smooth(.877,.946,p)*smooth(1.024,.964,p)
            x*=1.+.27*muzzle+.81*chamber
            z+=size*(chamber*(.068*smooth(.692,.748,h)-.017)-.037*muzzle)
            y-=size*.012*muzzle
        elif name=='wild-boar':
            z+=size*(.048*withers+.016*smooth(.906,1.,p))
            x*=1.+.059*withers+.13*smooth(.909,.967,p)*smooth(.995,.977,p)
        elif name=='zebra':
            x*=1.+.052*withers+.04*paw
            z+=size*(.016*withers+.012*smooth(.731,.837,p)*smooth(.88,1.,h))
        elif name in ('jaguar','fishing-cat'):
            # Long low back, rounded cheeks and slightly wider pads.
            x*=1.+.062*paw+.044*smooth(.701,.859,p)
            z+=size*(.019*withers+.021*smooth(.32,.195,p))
            y*=1.066 if name=='jaguar' else 1.032
        elif name=='red-panda':
            # Straighten the crouch, plant the hind paws beneath the pelvis
            # and trail the striped tail back instead of off to one side.
            tail=smooth(-.17,-.358,x)*smooth(.39,.247,p)
            face=smooth(.487,.762,p)*smooth(.236,.623,h)
            hips=smooth(.5,.247,p)*(1.-tail)
            lift=hips*smooth(.01,.226,h)
            rump=smooth(.278,.624,h)*smooth(.535,.341,p)
            z+=size*(.153*lift+.147*tail-.077*face-.096*rump)
            z-=.243*face*(z-.145)
            # Bend the plume along a circular arc without stretching the
            # longitudinal bands or folding the tip into the hind feet.
            length=max(0.,-x-.187)
            angle=min(1.236,length/.323)
            extra=length-.323*angle
            dx=-.187-.323*sin(angle)-extra*cos(angle)+(y-.747)*sin(angle)
            dy=.747+.323*(1.-cos(angle))+extra*sin(angle)+(y-.747)*cos(angle)
            x=(x-.339*smooth(.177,.666,p))*(1.-.197*face-.13*smooth(.67,.31,p))
            y+=size*.114*hips*(1.-smooth(.079,.398,h))
            x+=tail*(dx-x)
            y+=tail*(dy-y)
        elif name=='polar-bear':
            # Lengthen the neck and back and taper toward the narrow head.
            skull=smooth(.63,.848,p)
            y=y*1.212-size*.072*skull
            x*=.86-.088*skull+.083*paw
            z+=size*(.061*smooth(.043,.429,h)-.067*skull+.022*withers)
        pt.co=(x,y,z)
    mesh.update()


def weights(name,x,h,p,head,tail):
    if name in ('moose','saiga-antelope'):
        head=max(head,smooth(.742,.84,h)*smooth(.46,.672,p))
    if name=='red-panda':
        tail=max(tail,smooth(-.278,-.375,x)*smooth(.514,.327,p))
    if name=='jaguar':
        tail=max(tail,smooth(.206,.149,p)*smooth(.065,.23,h))
    if name in ('moose','wild-boar'):
        tail*=smooth(.36,.508,h)
    return head,tail


if __name__=='__main__':
    root=Path(sys.argv[sys.argv.index('--')+1]).resolve()
    selected=sys.argv[sys.argv.index('--')+2:]
    for rig in rigs:
        if not selected or rig[0] in selected:
            convert(root,rig,sculpt,weights)
