# make_sounds.py <models folder> <ffmpeg> — models/sounds/open-globe.ogg, open-twist.ogg, flip.ogg, close.ogg: the sounds of a
# journey film's opening and closing (bookends.js, whose times they follow), made here from nothing but arithmetic. CC0.
import os, subprocess, sys, tempfile, wave
import numpy as np
sr=48000; rng=None; out=None
def put(t,x,g=1.): i=int(t*sr); out[i:i+len(x)]+=x*g
T=lambda d: np.arange(int(d*sr))/sr
f=lambda n: 440*2**((n-69)/12)
def bell(n,d=1.4,dec=.4): t=T(d); return (np.sin(2*np.pi*f(n)*t)+.4*np.sin(2*np.pi*f(n)*2.76*t)*np.exp(-t/.1)+.15*np.sin(2*np.pi*f(n)*5.4*t)*np.exp(-t/.04))*np.minimum(1,t/.003)*np.exp(-t/dec)
def pluck(n,d=.5): t=T(d); return (np.sin(2*np.pi*f(n)*t)+.5*np.sin(4*np.pi*f(n)*t)*np.exp(-t/.06))*np.minimum(1,t/.003)*np.exp(-t/.13)
def boom(d=.9,f0=48,drop=7,dec=.22): t=T(d); return np.sin(2*np.pi*(f0*t+drop*(1-np.exp(-t/.05))))*np.exp(-t/dec)*np.minimum(1,t/.004)
def click(fc=1800,d=.05):
    t=T(d); return (rng.standard_normal(len(t))*np.exp(-t/.006)*.6+np.sin(2*np.pi*fc*t)*np.exp(-t/.012))*np.minimum(1,t/.0005)
def svf(x,fc,q=1.2):                      # a band-pass whose centre moves
    y=np.zeros(len(x)); lo=bp=0.0; g=2*np.sin(np.pi*np.minimum(fc,sr/6.5)/sr)
    for i in range(len(x)):
        lo+=g[i]*bp; hi=x[i]-lo-bp/q; bp+=g[i]*hi; y[i]=bp
    return y
def pad(notes,d,a=.25):
    t=T(d); x=sum(np.sin(2*np.pi*f(n)*t*(1+.002*k))+.3*np.sin(4*np.pi*f(n)*t) for k,n in enumerate(notes)); return x*np.minimum(1,t/a)*np.minimum(1,(d-t)/(d*.55))/len(notes)

def opening(twist):
    # the title lands
    put(.1,boom(1.1,44,9,.3),.9)
    for i in range(4): put(.1+i*.055,click(500,.06),.16)
    for i in range(4): put(.3+i*.06,click(1500+200*i),.2)
    put(.6,bell(96,.8,.2),.05); put(.66,bell(100,.8,.2),.04)
    # the globe winds up: a turbine that follows its speed, and the air
    t=T(2.75); sp=np.where(t<.35,.03,np.where(t<2.15,np.clip((t-.35)/1.8,0,1),0)); br=np.clip((t-2.15)/.55,0,1); sp=np.where(t<2.15,sp,(1-br)**2.2)
    ph=2*np.pi*np.cumsum(70+330*sp)/sr; whine=(np.sin(ph)+.5*np.sin(2*ph)+.25*np.sin(3.01*ph))*(.15+.85*sp)
    put(0,whine*np.minimum(1,t/.3)*np.minimum(1,(2.75-t)/.05),.12)
    air=svf(rng.standard_normal(len(t)),300+4200*sp**1.5,1.5)*(.05+.95*sp**1.3); put(0,air/np.abs(air).max(),.3)
    for at,n in (((.45,72),(.95,74),(1.5,76),(1.78,79),(2.0,81)) if twist else ((1.35,72),(1.67,76),(1.99,79),(2.31,84))): put(at,bell(n,1.2,.3),.2)
    if twist:
        # the brake
        t=T(.3); sq=np.sin(2*np.pi*np.cumsum(2100-1100*(t/.3)**.6)/sr)*(.6+.4*rng.standard_normal(len(t)))*np.minimum(1,t/.01)*np.minimum(1,(.3-t)/.08); put(2.28,svf(sq,np.full(len(t),1700.),2.5),.1)
        put(2.6,boom(.5,70,4,.12),.5); put(2.6,bell(84,1.2,.35),.22)
    else: put(2.72,bell(79,1.6,.5),.2); put(2.72,bell(84,1.6,.5),.14); put(2.7,boom(.6,55,4,.15),.3)
    # the dive
    t=T(1.5); u=t/1.5; e=np.clip((u-.12)/.75,0,1)**2.4; w=svf(rng.standard_normal(len(t)),180+5200*e,1.1)*(.04+e)*np.minimum(1,(1.5-t)/.18); put(3.0,w/np.abs(w).max(),.5)
    dn=np.sin(2*np.pi*np.cumsum(150-105*e)/sr)*e*np.minimum(1,(1.5-t)/.1); put(3.0,dn,.22)
    put(4.3,boom(1.4,40,12,.42),1.0); put(4.3,svf(rng.standard_normal(int(.9*sr))*np.exp(-T(.9)/.2),np.full(int(.9*sr),5200.),.8),.025)
    # the little loop, and the hand-over
    for i,n in enumerate((72,76,79,84,79,81,84,88)): put(4.5+i*.075,pluck(n),.2)
    put(4.62,click(700,.05),.1); put(4.86,click(900,.05),.1)
    for i in range(8): put(4.9+i*.055,click(2600,.03),.045)
    put(5.38,bell(91,1.2,.4),.1); put(5.1,pad((48,55,60,64,67,74),1.1,.35),.3)
def flip():
    for k in range(3): put(k*.028,click(1300+250*k),.26)
    put(.08,bell(88,.5,.14),.16)
def closing():
    # the map lets go: a swell, and the route untangles into a circle
    put(0,pad((36,48,55,62,64),1.6,.6),.5)
    for i,n in enumerate((60,62,64,67,69,72,74,76,79,81,84)): put(.42+i*.075,pluck(n,.6),.13+.008*i)
    put(1.28,bell(88,1.6,.5),.16)
    # pulling back: the air, from bright to dark
    t=T(1.8); u=t/1.8; e=np.sin(np.pi*np.clip(u,0,1))**1.6; w=svf(rng.standard_normal(len(t)),4200*(1-u)**1.8+220,1.1)*e; put(1.0,w/np.abs(w).max(),.42)
    up=np.sin(2*np.pi*np.cumsum(45+70*u**2)/sr)*e; put(1.0,up,.16)
    put(2.1,boom(.5,60,4,.12),.3)
    for i in range(4): put(2.27+i*.06,click(1500+200*i),.18)
    # the circle meets the rim
    put(2.7,boom(1.5,42,10,.45),.8)
    for n,g in ((72,.2),(79,.16),(84,.14),(88,.08)): put(2.7,bell(n,2.0,.6),g)
    # the year turns, the board dreams again
    t=T(.5); put(3.2,svf(rng.standard_normal(len(t)),600+3000*(t/.5),1.5)*np.sin(np.pi*t/.5)**2,.06); put(4.5,bell(86,1.2,.35),.1)
    # the line, part by part, over a warm chord
    for at,n in ((3.4,76),(3.67,79),(3.94,84)): put(at,bell(n,1.8,.55),.2)
    put(3.94,boom(1.2,33,3,.5),.35); put(3.3,pad((36,43,48,55,60,64,67,74),2.3,.7),.55)

def save(name,d,fade,peak,make):
    global out,rng
    rng=np.random.default_rng(5); N=int(d*sr); out=np.zeros(N+sr*3); make()
    x=out[:N].copy(); k=int(fade*sr); x[-k:]*=np.linspace(1,0,k)**1.5; wet=x.copy()
    for a,g in ((.037,.2),(.061,.15),(.097,.11),(.151,.07)): m=int(a*sr); wet[m:]+=x[:-m]*g
    m=int(.013*sr); R=wet.copy(); R[m:]=.78*wet[m:]+.22*wet[:-m]; y=np.tanh(np.stack([wet,R],1)/np.abs(wet).max()*1.5); y*=peak/np.abs(y).max()
    y[-480:]*=np.linspace(1,0,480)[:,None]
    f=os.path.join(tempfile.gettempdir(),"kp-"+name+".wav")
    with wave.open(f,"wb") as w: w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr); w.writeframes((y*32767).astype("<i2").tobytes())
    to=os.path.join(sys.argv[1],"sounds",name+".ogg")
    subprocess.run([sys.argv[2],"-v","error","-y","-i",f,"-c:a","libvorbis","-q:a","5","-map_metadata","-1","-fflags","+bitexact",to],check=True); os.remove(f)
    print(name,"rms %.1f dB, peak %.1f dB, %d bytes"%(20*np.log10(np.sqrt((y**2).mean())),20*np.log10(np.abs(y).max()),os.path.getsize(to)))
save("open-globe",6.2,.12,.2,lambda: opening(False))
save("open-twist",6.2,.12,.2,lambda: opening(True))
save("flip",.6,.1,.09,flip)
save("close",5.6,1.3,.2,closing)
