// Records what the Unity version answers, for tests/core.c, and generates core/fold_table.inc.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace Cartograph {
static partial class Program {
    sealed class Hash {
        public ulong Value=14695981039346656037;
        public void Add(byte b){Value=(Value^b)*1099511628211;}
        public void Add(int v){for(int i=0;i<4;i++)Add((byte)(v>>8*i));}
        public void Add(float v)=>Add(BitConverter.SingleToInt32Bits(v));
        public void Add(string s){foreach(byte b in Encoding.UTF8.GetBytes(s))Add(b);Add((byte)0);}
        public void Add(Pt p){Add(p.X);Add(p.Y);}
        public void Add(PathData p){Add(p.Points.Length);foreach(var q in p.Points)Add(q);}
        public override string ToString()=>Value.ToString("x16");
    }
    static string N(float v)=>v.ToString("R",CultureInfo.InvariantCulture);
    static StreamWriter Create(string path)=>new StreamWriter(path,false,new UTF8Encoding(false)){NewLine="\n"};

    static void Main(string[] args){
        CultureInfo.CurrentCulture=CultureInfo.GetCultureInfo("en-US");
        string root=args[0],tests=Path.Combine(root,"tests","reference");
        FoldTable(Path.Combine(root,"core","fold_table.inc"));
        var clock=System.Diagnostics.Stopwatch.StartNew();
        var a=new Atlas(args[1]);
        Console.WriteLine($"load {clock.ElapsedMilliseconds} ms");
        var ids=a.All.Select((p,i)=>(p,i)).ToDictionary(t=>t.p,t=>t.i);

        using(var w=Create(Path.Combine(tests,"atlas.txt"))){
            var h=new Hash();
            foreach(var p in a.All){
                foreach(var s in new[]{p.Name,p.Continent,p.Country,p.Capital,p.Flag,p.Summary,p.Details})h.Add(s);
                h.Add((byte)(p.Eligible?1:0));h.Add(p.Pin);h.Add(p.Rings.Count);
                foreach(var r in p.Rings)h.Add(r);
                h.Add(p.Rings.IndexOf(p.Focus));
                foreach(int n in p.Neighbours.Select(q=>ids[q]).OrderBy(n=>n))h.Add(n);
            }
            var g=new Hash();
            foreach(var p in a.Rivers.Concat(a.Lakes))g.Add(p);
            w.WriteLine($"{a.World.Count}\t{a.Regions.Count}\t{a.All.Count}\t{a.Rivers.Length}\t{a.Lakes.Length}");
            w.WriteLine($"{h}\t{g}");
        }

        using(var w=Create(Path.Combine(tests,"picks.txt"))){
            var rng=new Random(7);
            var layers=new List<List<Place>>{a.World};layers.AddRange(a.Regions.Values);
            for(int i=0;i<3000;i++){
                int k=i<1500?0:1+rng.Next(layers.Count-1);
                var layer=layers[k];
                var near=layer[rng.Next(layer.Count)].Focus;
                var q=i%3==0&&k==0?new Pt((float)(rng.NextDouble()*360-180),(float)(rng.NextDouble()*180-90)):
                    new Pt(near.L+(float)rng.NextDouble()*near.Width,near.B+(float)rng.NextDouble()*near.Height);
                var p=a.Pick(layer,q);
                w.WriteLine($"{k}\t{N(q.X)}\t{N(q.Y)}\t{(p==null?-1:ids[p])}");
            }
        }

        using(var w=Create(Path.Combine(tests,"search.txt"))){
            var rng=new Random(11);
            var queries=new List<string>{"","i","Illinois","Springfield Illinois","springfield il","Tokyo","Kenya","san","SAN JOSÉ","são paulo","Zürich",
                "new york","köln","東京","Москва","saint","st. john's","paris texas","paris fr","victoria","xyzzy","a","Côte d'Ivoire","al","washington"};
            for(int i=0;i<175;i++){
                string n=i%2==0?a.Towns[rng.Next(a.Towns.Count)].Name:a.All[rng.Next(a.All.Count)].Name;
                queries.Add(i%5==0?n:n.Substring(0,Math.Min(n.Length,2+rng.Next(7))));
            }
            foreach(string q in queries){
                w.WriteLine("?\t"+q);
                foreach(var m in Matches(a,q))w.WriteLine($"{m.score}\t{m.name}\t{m.note}");
            }
        }

        using(var w=Create(Path.Combine(tests,"frames.txt"))){
            Place By(string n)=>a.World.First(p=>p.Name==n);
            void Frame(string layer,int width,int height,float ui,Pt at,float zoom,string selected,string wrong,bool water){
                var list=layer==""?a.World:a.Regions[layer];
                var c=new Chart{Regional=new RegionalRoads(""),Water=water,Roads=false};
                c.Resize(width,height);
                var chosen=list.FirstOrDefault(p=>p.Name==selected);
                if(zoom>0)c.View(at,zoom);else if(chosen!=null)c.Fit(chosen.Focus,1.5f);else c.Fit(By(layer).Focus,1.23f);
                c.Magnify(1.6f,width*.3f,height*.7f);
                clock.Restart();
                c.Draw(a,list,chosen,list.FirstOrDefault(p=>p.Name==wrong),ui);
                double ms=clock.Elapsed.TotalMilliseconds;
                var h=new Hash();foreach(int v in c.Pixels)h.Add(v&0xffffff);
                w.WriteLine(string.Join("\t",layer,width,height,N(ui),N(at.X),N(at.Y),N(zoom),selected,wrong,water?1:0,N(c.Center.X),N(c.Center.Y),N(c.Zoom),h));
                Console.WriteLine($"{layer} {selected} {width}x{height}: {ms:F1} ms");
            }
            for(int warm=0;warm<2;warm++){
                if(warm==1)w.BaseStream.Position=0;
                Frame("",1016,712,1,new Pt(0,0),1,"","",true);
                Frame("",2560,1700,2.5f,new Pt(0,0),1,"Brazil","",true);
                Frame("",1016,712,1,new Pt(0,0),0,"Italy","France",true);
                Frame("",1016,712,1.25f,new Pt(-90,40),12,"United States of America","",true);
                Frame("",801,333,.9f,new Pt(179,65),4,"Russia","",false);
                Frame("Japan",1016,712,1,new Pt(0,0),0,"Tokyo","Osaka",true);
                Frame("Canada",1500,900,1.4f,new Pt(0,0),0,"","",true);
                Frame("Kenya",640,480,1,new Pt(36.82f,-1.29f),510,"","",true);
                Frame("",50,40,1,new Pt(12.45f,41.9f),12000,"Italy","",true);
                w.Flush();
            }
        }
    }

    // LivingAtlas.Matches in Explore.cs, without the actions and the towns.
    static List<(int score,string name,string note)> Matches(Atlas book,string query){
        string key=Atlas.Fold(query);
        var pool=new List<(int score,string name,string note)>();
        int Score(string t){
            string value=Atlas.Fold(t);
            return value==key?0:value.StartsWith(key,StringComparison.Ordinal)?2:value.Contains(key)?6:100;
        }
        foreach(var f in book.All){
            int s=Math.Min(Score(f.Name),Score(f.Capital));
            if(s>=100)continue;
            bool regional=!string.IsNullOrEmpty(f.Country)&&book.Regions.TryGetValue(f.Country,out var ls)&&ls.Contains(f);
            pool.Add((s+(regional?1:0),f.Name,(regional?f.Country:f.Continent)+(f.Capital!=""?"   /   "+f.Capital:"")));
        }
        return pool.OrderBy(m=>m.score).ThenBy(m=>m.name).Take(8).ToList();
    }

    // Atlas.Fold works on each UTF-16 unit by itself, so a table can say what it gives.
    // An entry is the distance to the result. 0x8000 drops the character; 0x8001 to 0x8fff is a sequence.
    static void FoldTable(string path){
        var pages=new List<ushort[]>();var number=new byte[256];
        var sequences=new List<string>();
        for(int p=0;p<256;p++){
            var page=new ushort[256];
            for(int i=0;i<256;i++){
                char c=(char)(p*256+i);string f;
                if(c>=0xAC00&&c<=0xD7A3){page[i]=0;continue;}       // Hangul is worked out instead
                if(char.IsSurrogate(c)||c>=0xFFFE)f="";
                else f=Atlas.Fold(c.ToString());
                if(f=="")page[i]=0x8000;
                else if(f.Length==1&&(ushort)(f[0]-c) is (<0x8000 or >=0x9000))page[i]=(ushort)(f[0]-c);
                else{
                    int k=sequences.IndexOf(f);
                    if(k<0){k=sequences.Count;sequences.Add(f);}
                    page[i]=(ushort)(0x8001+k);
                }
            }
            int same=pages.FindIndex(q=>q.SequenceEqual(page));
            if(same<0){same=pages.Count;pages.Add(page);}
            number[p]=(byte)same;
        }
        if(Atlas.Fold("각")!="\u1100\u1161\u11a8")throw new Exception("Hangul");
        using var w=Create(path);
        w.WriteLine("/* Generated by tools/reference from Atlas.Fold and .NET's Unicode data. Do not edit. */");
        void Row<T>(IEnumerable<T> values,Func<T,string> text){
            foreach(var line in values.Chunk(16))w.WriteLine("    "+string.Join(",",line.Select(text))+",");
        }
        w.WriteLine("static const uint8_t fold_page[256] = {");Row(number,v=>v.ToString());w.WriteLine("};");
        w.WriteLine($"static const uint16_t fold_delta[{pages.Count}][256] = {{");
        foreach(var page in pages){w.WriteLine("  {");Row(page,v=>v==0?"0":"0x"+v.ToString("x"));w.WriteLine("  },");}
        w.WriteLine("};");
        int longest=sequences.Max(s=>s.Length);
        w.WriteLine($"static const uint16_t fold_sequence[{sequences.Count}][{longest+1}] = {{");
        foreach(var s in sequences)w.WriteLine("    {"+string.Join(",",s.Select(c=>"0x"+((int)c).ToString("x")))+"},");
        w.WriteLine("};");
        Console.WriteLine($"fold: {pages.Count} pages, {sequences.Count} sequences");
    }
}
}
