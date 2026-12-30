// What RegionalRoads.cs and Chart.cs make of the streets in some views, for tests/streets.c.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;

namespace Cartograph {
static partial class Program {
    // Small and light views of regions in tests/maps
    static readonly (string name,float x,float y)[] Small={("Andorra",1.52f,42.51f),("Monaco",7.42f,43.735f),("Cairo",-89.18f,37.005f)};

    static void Streets(Atlas a,string atlas,string maps,string path,int random){
        using var w=Create(path);
        var regional=new RegionalRoads(atlas);
        typeof(RegionalRoads).GetField("root",BindingFlags.NonPublic|BindingFlags.Instance).SetValue(regional,maps);
        void View(int width,int height,float x,float y,float zoom){
            var c=new Chart{Regional=regional};
            c.Resize(width,height);c.View(new Pt(x,y),zoom);
            regional.Error="";
            var clock=System.Diagnostics.Stopwatch.StartNew();
            var list=regional.Fetch(c.Geo(0,0),c.Geo(c.W,c.H));
            double fetch=clock.Elapsed.TotalMilliseconds;
            if(regional.Error!="")Console.WriteLine(regional.Error);
            var h=new Hash();
            foreach(var r in list){h.Add(r.Rank);h.Add(r.Label??"-");h.Add(r.Line);}
            var names=new Hash();int count=0;
            foreach(var r in list){
                if(zoom<260||r.Label==null)continue;
                if(r.Rank>=3&&c.Zoom<1800||r.Rank==2&&c.Zoom<560)continue;
                if((r.Line.Width+r.Line.Height)*c.Scale<55)continue;
                var mid=c.Screen(r.Line.Points[r.Line.Points.Length/2]);
                if(mid.X<0||mid.X>c.W||mid.Y<0||mid.Y>c.H)continue;
                names.Add(r.Label);names.Add(mid);count++;
            }
            regional.Visible=list;
            clock.Restart();
            c.Draw(a,a.World,a.Pick(a.World,new Pt(x,y)),null,1);
            double draw=clock.Elapsed.TotalMilliseconds;
            var p=new Hash();foreach(int v in c.Pixels)p.Add(v&0xffffff);
            regional.Visible=new List<Road>();
            w.WriteLine(string.Join("\t",width,height,N(x),N(y),N(zoom),list.Count,h,count,names,p,fetch.ToString("F1"),draw.ToString("F1")));
        }
        if(random==0)foreach(var s in Small){
            foreach(float zoom in new[]{65f,130f,300f,519f})if(s.name!="Cairo")View(640,480,s.x,s.y,zoom);
            foreach(float zoom in new[]{2300f,5200f,12000f})View(640,480,s.x,s.y,zoom);
        }
        var rng=new Random(41);
        for(int i=0;i<random;i++){
            var t=a.Towns[rng.Next(a.Towns.Count)].Pos;
            View(i%3==0?2400:1016,i%3==0?1500:712,t.X+(float)rng.NextDouble()*.1f,t.Y,(float)(65*Math.Pow(12000/65.0,rng.NextDouble())));
        }
        Console.WriteLine($"streets: {path}");
    }
}
}
