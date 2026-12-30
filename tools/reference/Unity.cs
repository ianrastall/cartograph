// The little of Unity that RegionalRoads.cs uses, so that it can be compiled unchanged.
using System;
using System.Text.Json;
namespace UnityEngine {
public static class JsonUtility {public static T FromJson<T>(string s)=>JsonSerializer.Deserialize<T>(s,new JsonSerializerOptions{IncludeFields=true});}
public static class Time {public static float realtimeSinceStartup=>Environment.TickCount64/1000f;}
public static class Debug {public static void LogWarning(string s)=>Console.WriteLine(s);}
}
