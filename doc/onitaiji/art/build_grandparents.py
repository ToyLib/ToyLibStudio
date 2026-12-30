"""村の二人を生成する。Python 3、外部依存なし。"""
import sys
from math import pi, cos, sin, sqrt
from character_rig import Rig, palette, add, sub, mul, unit, cross

shared = [('Idle',4), ('Walk',1.4), ('Run',.96), ('Talk',3.2), ('Bow',2.6), ('Welcome',3)]
sides = [(-1,'R'),(1,'L')]


def build(man, young=False):
    name = 'Grandfather' if man else 'Grandmother'
    motions = shared + ([('CarryWood',1.6), ('Guard',3), ('SwordCut',2.4)] if man else
                        [('CarryBasket',1.6), ('Pray',4), ('Worry',3.6)])
    colors = dict(palette, skin='ce8050' if man else 'edac79', robe='606038' if man else '893f53',
                  pants='40373e', vest='483331', trim='67443a', moss='928251', wine='642c42',
                  silver='c1bcb5', steel='bccfd8', pearl='ffefce', brass='b6752a', navy='33354c')
    if young:
        name = 'Young' + name
        colors.update(hair='272133', silver='443641', grey='362b3c',
                      robe='304f5c' if man else 'a53743', vest='47373a' if man else 'f3dfbc')
    r = Rig(colors)
    r.hidden={"Eyes","Blade","Wood","Basket","Amulet"}
    ball, sweep = r.ball, r.sweep

    def joint(b,p,parent):
        r.joint(b,p,parent)
        r.bone=b

    def cord(c,width,*points):
        sweep(c,[(*p,width) for p in points],8)

    def flower(x,y,z,size):
        for k in range(5):
            a=2*pi*k/5
            px,py=x+size*.57*sin(a),y+size*.57*cos(a)
            ball('brass',px,py,z,.46*size,.46*size,.19*size)
            ball('gold',px,py,z+.012,.39*size,.39*size,.18*size)
            cord('belt',.006,(x,y,z+.036),(px,py,z+.032))
        ball('belt',x,y,z+.043,.028,.028,.02)

    joint('Root',(0,0,0),None)
    joint('Hip',(0,1,0),'Root')
    joint('Spine',(0,1.33,0),'Hip')
    joint('Head',(0,2.13,.04),'Spine')
    joint('Jaw',(0,2.325,.514),'Head')
    joint('Eyes',(0,2.548,.514),'Head')
    for s,side in sides:
        x=s*(.266 if man else .177)
        joint('Leg.'+side,(x,1.04,0),'Hip')
        sweep('pants' if man else 'wine',[(x,.47,0,.128),(x,.56,0,.235),(x,.78,0,.2),(x,1.07,0,.18)])
        joint('Shin.'+side,(x,.55,0),'Leg.'+side)
        sweep('cream',[(x,.11,0,.096),(x,.54,0,.135)])
        if man:
            for i in range(3):
                for sign in (-1,1):
                    y=.225+i*.109
                    cord('sole',.012,(x-.119,y-.05*sign,.062),(x,y,.147),(x+.119,y+.05*sign,.062))
        joint('Foot.'+side,(x,.135,0),'Shin.'+side)
        ball('sole',x,.046,.069,.166,.046,.296,16)
        ball('straw',x,.072,.069,.167,.032,.296,16)
        ball('skin' if man else 'pearl',x,.134,.078,.144,.083,.234)
        if man:
            for j in range(5):
                ball('skin',x+s*(j-2)*.054,.125,.292-.012*j,.036,.041,.056,8)
        for sign in (-1,1):
            cord('straw',.026,(x+sign*.148,.086,.11),(x+sign*.08,.199,.164),(x,.173,.26))

    r.bone='Hip'
    if man:
        sweep('pants',[(0,.874,0,.488,.32),(0,1.35,0,.461,.314)],20)
    else:
        sweep('wine',[(0,.27,0,.536,.451),(0,.48,0,.534,.45),(0,1.3,0,.411,.332)],24)
        sweep('robe',[(0,.345,0,.558,.467),(0,.86,0,.517,.428),(0,1.43,0,.418,.34)],24)
        # 前掛けは後ろに回り込まないよう、前だけに曲面を重ねる。
        sweep('cream',[(0,.52,.374,.431,.106),(0,.92,.337,.415,.112),(0,1.405,.282,.355,.097)],24)
        sweep('pearl',[(0,1.338,0,.457,.368),(0,1.411,0,.455,.368)],24)
    r.bone='Spine'
    ball('skin',0,2.084,.01,.269,.23,.239)
    w=.598 if man else .472
    sweep('robe',[(0,1.29,0,.445,.337),(0,1.72,0,w,.383),(0,1.978,0,w,.34),(0,2.116,0,.264,.245)],24)
    for s in [-1,1]:
        cord('cream',.043,(s*.224,2.116,.15),(s*.114,1.971,.325),(-s*.012,1.84,.362))
        cord('robe' if man else 'rust',.039,(s*.276,2.101,.174),(s*.172,1.947,.318),(0,1.8,.342))
    if man:
        sweep('navy',[(0,1.241,0,.506,.378),(0,1.463,0,.52,.38)],20)
        ball('fold',0,1.344,.378,.105,.095,.062)
        for s in [-1,1]:
            sweep('navy',[(0,1.369,.378,.067),(s*.092,1.23,.401,.093),(s*.147,1.02+s*.05,.394,.082,.037)])
            x=s*.431
            sweep('vest',[(x,.911,0,.203,.375),(s*.376,1.39,0,.181,.327),(x,1.952,0,.242,.336),(s*.368,2.109,0,.179,.222)],16)
            cord('trim',.024,(s*.263,.92,.202),(s*.214,1.42,.211),(s*.211,1.965,.166),(s*.24,2.09,.145))
            for y,z in [(1.04,.379),(1.938,.339)]:
                for i in [-1,0,1]:
                    for k in [-1,1]:
                        cord('cream',.007,(x+i*.047,y+k*.014,z),(x+i*.047,y+k*.062,z-.007))
                        cord('cream',.007,(x+k*.014,y+i*.045,z),(x+k*.062,y+i*.045,z-.007))
        ball('vest',0,1.672,-.253,.514,.472,.164)
    else:
        sweep('moss',[(0,1.39,0,.468,.382),(0,1.597,0,.48,.39)],24)
        sweep('cream',[(0,1.486,0,.475,.387),(0,1.506,0,.477,.388)],24)
        for s in [-1,1]:
            ball('moss',s*.16,1.486,-.415,.181,.154,.109)
            sweep('moss',[(s*.08,1.47,-.451,.089),(s*.153,1.194,-.45,.109),(s*.188,1.06+.084*s,-.471,.086,.036)])
        ball('moss',0,1.491,-.503,.089,.11,.066)

    # 腕は肩と手の目標位置から肘を求める。各部品の基準方向は下向き。
    shoulder=.555 if man else .432
    for s,side in sides:
        x=shoulder*s
        joint('Arm.'+side,(x,1.934,0),'Spine')
        sweep('robe',[(x,1.475,0,.191,.206),(x,1.88,0,.197,.222),(x,2.01,0,.127,.166)])
        if man:
            sweep('cream',[(x,1.453,0,.214,.228),(x,1.562,0,.221,.234)])
        joint('Forearm.'+side,(x,1.48,0),'Spine')
        sweep('skin',[(x,1.03,0,.084),(x,1.35,0,.131),(x,1.495,0,.111)])
        if not man:
            sweep('robe',[(x,1.106,0,.214,.234),(x,1.468,0,.179,.195),(x,1.562,0,.151,.167)])
            sweep('rust',[(x,1.084,0,.216,.235),(x,1.123,0,.216,.235)])
            for j in range(16):
                a=j*pi/8
                ball('cream',x+.215*cos(a),1.163,.23*sin(a),.017,.009,.017,6)
        joint('Hand.'+side,(x,1.035,0),'Spine')
        ball('skin',x,.959,.013,.099,.13,.079)
        for i in range(4):
            ball('skin',x+(i-1.5)*.042,.871+abs(i-1)*.012,.033,.025,.075,.043,8)
        ball('skin',x-s*.081,.98,.062,.041,.071,.046)
    r.bone='Head'
    if man:
        sweep('skin',[(0,2.147,.108,.272,.302),(0,2.232,.121,.366,.381),(0,2.481,.083,.444,.45),(0,2.752,.049,.42,.407),(0,2.897,.018,.287,.297)],24)
        ball('silver',0,2.647,-.135,.478,.394,.397,20)
        ball('silver',0,2.815,.018,.438,.215,.446,20)
        for j in range(13):
            a=j*2*pi/13
            x,z=.342*cos(a),.321*sin(a)-.05
            sweep('silver' if j%2 else 'hair',[(x*.77,2.79,z*.88,.133),(x,2.942,z-.075,.114),(x*1.39-.069,3.111-.089*abs(x)*2,z-.24,.004)])
        sweep('cream',[(0,2.715,0,.468,.47),(0,2.846,0,.463,.47)],28)
        for j in range(36):
            a=j*pi/18
            cord('straw',.009,(.469*cos(a),2.723,.471*sin(a)),(.464*cos(a+.128),2.838,.47*sin(a+.128)))
        ball('cream',0,2.786,-.494,.094,.089,.098)
        for s in [-1,1]:
            sweep('cream',[(0,2.79,-.501,.044),(s*.13,2.72,-.566,.065),(s*.17,2.611,-.618,.058)])
        for j in range(-6,7) if not young else ():
            x=j*.036
            sweep('hair',[(x,2.226,.48-x*x*1.5,.021),(x,2.167,.463-x*x*1.5,.034),(x,2.134+.56*x*x,.425-x*x,.009)])
    else:
        ball('hair',0,2.587,-.095,.535,.496,.46,24)
        ball('skin',0,2.524,.096,.448,.443,.427,28)
        ball('grey',0,2.355,-.481,.373,.269,.266,20)
        for j in range(-2,3):
            ball('hair',j*.103,2.37,-.577,.15,.223-.024*abs(j),.175)
        for s in [-1,1]:
            for j in range(3):
                sweep('hair' if j!=1 else 'grey',[(0,2.937,.277-.132*j,.089),(s*.216,2.897+.041*j,.312-.135*j,.123),(s*.414,2.68,.198-.163*j,.117),(s*.472,2.462,.053-.138*j,.105),(s*.345,2.347,-.238-.072*j,.044)])
            sweep('hair',[(s*.4,2.666,.246,.046),(s*.414,2.412,.252,.03),(s*.361,2.268,.258,.036),(s*.393,2.144,.265,.022),(s*.435,2.131,.246,.002)])
        flower(.398,2.803,.353,.121)
        joint('Tassel',(.462,2.759,.369),'Head')
        cord('rope',.017,(.462,2.759,.369),(.47,2.649,.37))
        ball('rope',.47,2.674,.37,.044,.043,.043)
        sweep('rope',[(.47,2.647,.37,.019),(.47,2.518,.37,.042)])
    r.bone='Head'
    for s in [-1,1]:
        ball('skin',s*.423,2.453,.046,.089,.126,.089)
        ball('chin',s*.438,2.449,.112,.043,.077,.034)
        if not man:
            ball('skin',s*.207,2.421,.384,.158,.108,.082)
        brow=.044 if man else .026
        sweep('hair' if young else 'white',[(s*.071,2.628,.504,.009),(s*.148,2.675,.477,brow),(s*.241,2.675,.418,brow),(s*.334,2.626,.324,.008)])
        sweep('ink',[(s*.071,2.532,.531,.006),(s*.144,2.565,.513,.014),(s*.203,2.568,.482,.013),(s*.283,2.519,.428,.004)])
        if not young:
            cord('blush',.006,(s*.247,2.49,.459),(s*.285,2.49,.427),(s*.315,2.503,.399))
            cord('blush',.006,(s*.16,2.412,.482),(s*.202,2.369,.457),(s*.209,2.332,.445))
        r.bone='Eyes'
        ball('cream',s*.164,2.526,.503,.083,.036,.019)
        ball('iris',s*.152,2.527,.52,.034,.034,.014)
        ball('ink',s*.152,2.527,.528,.022,.023,.009)
        ball('white',s*.144,2.538,.537,.007,.007,.006,8)
        r.bone='Head'
    ball('skin',0,2.469,.514,.106 if man else .074,.065,.086,16)
    r.bone='Jaw'
    sweep('ink',[(-.165,2.367,.467,.005),(-.086,2.338,.499,.011),(0,2.334,.51,.013),(.086,2.338,.499,.011),(.165,2.367,.467,.005)])

    if man:
        joint('Sheath',(.518,1.379,.401),'Hip')
        cord('ink',.049,(.518,1.379,.401),(.649,1.043,-.439),(.67,1.003,-.73))
        ball('belt',.67,1.003,-.73,.054,.053,.057)

        cord('rope',.019,(.564,1.367,.431),(.607,1.286,.449),(.625,1.119,.431))
        joint('Hilt',(.518,1.379,.425),'Sheath')
        flower(.518,1.379,.421,.098)
        cord('navy',.046,(.518,1.379,.425),(.38,1.554,.695))
        for j in range(6):
            ball('cream',.544-.023*j,1.41+.029*j,.458+.045*j,.018,.018,.018,8)
        ball('belt',.38,1.554,.695,.053,.049,.051)
        # 独立した刀身を右手に持たせ、納刀中は縮小して隠す。
        joint('Blade',(-shoulder,.964,0),'Hand.R')
        x=-shoulder
        cord('navy',.041,(x,.964,-.23),(x,.964,.165))
        ball('belt',x,.964,-.23,.046,.047,.036)
        flower(x,.964,.17,.104)
        sweep('steel',[(x,.964,.195,.021,.053),(x,.964,1.19,.016,.045),(x,1.03,1.578,.012,.033),(x,1.09,1.685,.001)])
        cord('white',.008,(x,.911,.206),(x,.919,1.19),(x,.997,1.578),(x,1.09,1.685))
        joint('Wood',(0,1.326,.655),'Spine')
        for y,z in [(1.286,.568),(1.286,.744),(1.445,.652),(1.445,.835),(1.594,.722)]:
            cord('wood',.103,(-.507,y,z),(.507,y,z))
            for s in [-1,1]:
                ball('straw',s*.508,y,z,.009,.09,.09,8)
        for x in [-.274,.274]:
            sweep('cream',[(x,1.421+.282*cos(j*pi/10),.701+.247*sin(j*pi/10),.022) for j in range(20)],7,True)
    else:
        joint('Basket',(0,1.317,.674),'Spine')
        sweep('wood',[(0,1.206,.674,.312,.228),(0,1.477,.674,.493,.332)],24)
        for j in range(7):
            y=1.22+.042*j
            sweep('straw',[( (.329+.028*j)*cos(i*pi/16),y,.674+(.239+.016*j)*sin(i*pi/16),.019) for i in range(32)],7,True)
        for j in range(18):
            a=j*pi/9
            cord('belt',.017,(.33*cos(a),1.212,.674+.24*sin(a)),(.503*cos(a),1.478,.674+.343*sin(a)))
        ball('navy',0,1.479,.677,.427,.116,.297,20)
        ball('robe',-.09,1.561,.68,.28,.075,.216,16)
        joint('Amulet',(0,1.779,.55),'Spine')
        sweep('rope',[(0,1.648,.555,.084,.04),(0,1.798,.555,.084,.04),(0,1.85,.555,.049,.032)])
        flower(0,1.736,.594,.062)
        r.ring('rope',0,1.864,.551,.05,.012)

    def pose(clip,t,key,turn,move):
        a=2*pi*t
        f,g,h=sin(a),cos(a),(1-cos(a))/2
        carry=clip.startswith('Carry')
        stride={'Walk':20,'Run':27}.get(clip,15 if carry else 0)*(1 if man else .67)
        bow=h if clip=='Bow' else 0
        talk=h if clip=='Talk' else 0
        greet=h if clip=='Welcome' else 0
        prayer=min(1,h*2) if clip=='Pray' else 0
        worry=h if clip=='Worry' else 0
        sword=clip in ('Guard','SwordCut')
        cut=clip=='SwordCut'
        swing=0
        if cut:
            u=min(1,max(0,(t-.37)/.22))
            swing=(1-cos(u*pi))/2
        ready=min(1,h*2.7) if sword else 0
        hip_y=.905*(cos(stride*f*pi/180)-1)
        move('Hip',.018*g if stride else 0,hip_y)
        move('Spine',0,.011*f if not stride else 0,0)
        turn('Spine',1.2*f+21*bow+7*prayer+5*worry+6*ready, .15*stride*f+ready*(-21+44*swing),1*f)
        turn('Head',1.8*f+13*bow+9*prayer+11*worry-5*greet+talk*5*sin(3*a),-4*f+ready*(19-40*swing),2*g+6*worry)
        key('Jaw','scale',(1,1+talk*(.5+sin(5*a)**2)+1.3*greet-.87*(1 if sword else worry),1))
        move('Eyes',0,0,0 if young or sword or worry else -.15)
        key('Eyes','scale',(1,.91 if young or sword or worry else .01,1))
        def show(b,visible):
            key(b,'scale',(1 if visible else .001,)*3)
        if man:
            show('Hilt',not sword)
            show('Blade',sword)
            show('Wood',carry)
        else:
            turn('Tassel',4*f,0,7*g+6*sin(2*a))
            show('Basket',carry)
            show('Amulet',clip=='Pray')
            move('Amulet',0,-.29*(1-prayer),.198*prayer)
        for s,side in sides:
            bend=stride*max(0,s*g)*1.12
            turn('Leg.'+side,-s*stride*f-.42*bend)
            turn('Shin.'+side,bend)
            turn('Foot.'+side,s*stride*f-.58*bend)
            origin=(s*shoulder,1.934,0)
            wrist=(s*(shoulder+.16),1.087+.068*abs(f)*bool(stride),.13-s*stride*.009*f)
            def reach(target,weight):
                nonlocal wrist
                wrist=add(wrist,mul(sub(target,wrist),weight))
            reach((s*.66,1.58+.08*f,.638),talk*(1 if s>0 else .42))
            reach((s*1.16,1.914,.397),greet)
            reach((s*.115,1.734,.646),prayer)
            if s>0:
                reach((.204,1.793,.54),worry)
            if carry:
                wrist=(s*.472,1.185 if man else 1.222,.6)
            angle=0
            if sword:
                if s<0:
                    wrist=(-.56+.62*swing*ready,1.449+(.688 if cut else .113)*ready-.79*swing*ready,.595+.09*ready)
                    angle=-28+ready*(-38+94*swing)
                else:
                    wrist=(.589,1.385,.368)
            # 等長の上腕と前腕。肘は体の外側と下へ逃がす。
            direction=unit(sub(wrist,origin))
            length=min(.898,sqrt(sum(x*x for x in sub(wrist,origin))))
            axis=unit(cross(direction,cross((s*.6,-1,-.48),direction)))
            elbow=add(add(origin,mul(direction,length/2)),mul(axis,sqrt(.45**2-(length/2)**2)))
            wrist=add(origin,mul(direction,length))
            def aim(b,start,end):
                v=unit(sub(end,start))
                q=unit((-v[2],0,v[0],1-v[1]))
                key(b,'rotation',q)
            aim('Arm.'+side,origin,elbow)
            aim('Forearm.'+side,elbow,wrist)
            move('Forearm.'+side,*sub(elbow,r.bones['Forearm.'+side][0]))
            move('Hand.'+side,*sub(wrist,r.bones['Hand.'+side][0]))
            turn('Hand.'+side,angle-25*talk-16*greet,0,(-s*68 if carry else -s*159*prayer+s*57*greet-s*108*worry*(s>0)))
    r.export(name,motions,pose)


if __name__=='__main__':
    for man in (True, False):
        build(man, '--young' in sys.argv)
