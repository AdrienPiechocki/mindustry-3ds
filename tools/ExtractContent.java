// Dumps all of Mindustry's built-in content to JSON by running the game's own code, headless.
// GPL-3.0. Build and run against server-release.jar (see README).
import arc.*;
import arc.backend.headless.*;
import arc.graphics.Color;
import arc.struct.*;
import java.io.*;
import java.lang.reflect.*;
import java.util.*;
import mindustry.*;
import mindustry.core.*;
import mindustry.ctype.*;
import mindustry.content.TechTree;
import mindustry.net.Net;

public class ExtractContent {
    static StringBuilder out = new StringBuilder();
    // presentation-only types that the port does not read
    static final String[] SKIP = {"arc.graphics.g2d", "arc.audio", "mindustry.entities.Effect", "mindustry.graphics",
        "mindustry.world.draw", "arc.func", "java.lang.reflect", "mindustry.entities.part", "mindustry.maps",
        "mindustry.ai", "mindustry.game.Schematic"};

    static void str(String s) {
        out.append('"');
        for (char c : s.toCharArray()) {
            if (c == '"' || c == '\\') out.append('\\').append(c);
            else if (c < 32) out.append(String.format("\\u%04x", (int) c));
            else out.append(c);
        }
        out.append('"');
    }

    static boolean skipped(Class<?> c) {
        for (String s : SKIP) if (c.getName().startsWith(s)) return true;
        return false;
    }

    static void value(Object v, int depth, Set<Object> seen) throws Exception {
        if (v == null) out.append("null");
        else if (v instanceof Float || v instanceof Double) {
            double d = ((Number) v).doubleValue();
            out.append(Double.isFinite(d) ? v.toString() : "null");
        } else if (v instanceof Number || v instanceof Boolean) out.append(v);
        else if (v instanceof String || v instanceof Character || v instanceof Enum) str(v.toString());
        else if (v instanceof Color) str(v.toString());
        else if (v instanceof MappableContent && depth > 0) str(((MappableContent) v).name);
        else if (depth > 5 || skipped(v.getClass()) || seen.contains(v)) out.append("null");
        else {
            seen.add(v);
            if (v.getClass().isArray()) {
                out.append('[');
                for (int i = 0; i < Array.getLength(v); i++) { if (i > 0) out.append(','); value(Array.get(v, i), depth + 1, seen); }
                out.append(']');
            } else if (v instanceof ObjectMap) {
                out.append('[');
                boolean first = true;
                for (Object o : ((ObjectMap<?, ?>) v).entries()) {
                    ObjectMap.Entry<?, ?> e = (ObjectMap.Entry<?, ?>) o;
                    if (!first) out.append(','); first = false;
                    out.append('['); value(e.key, depth + 1, seen); out.append(','); value(e.value, depth + 1, seen); out.append(']');
                }
                out.append(']');
            } else if (v instanceof Iterable) {
                out.append('[');
                boolean first = true;
                for (Object o : (Iterable<?>) v) { if (!first) out.append(','); first = false; value(o, depth + 1, seen); }
                out.append(']');
            } else {
                Class<?> type = v.getClass();
                while (type.isAnonymousClass()) type = type.getSuperclass();
                out.append("{\"class\":"); str(type.getSimpleName());
                Set<String> names = new HashSet<>();
                for (Field f : v.getClass().getFields()) {
                    if (Modifier.isStatic(f.getModifiers()) || !names.add(f.getName())) continue;
                    Object child = f.get(v);
                    if (child != null && skipped(child.getClass())) continue;
                    out.append(','); str(f.getName()); out.append(':'); value(child, depth + 1, seen);
                }
                out.append('}');
            }
            seen.remove(v);
        }
    }

    static void write(File dir, String name) throws Exception {
        try (Writer w = new OutputStreamWriter(new FileOutputStream(new File(dir, name)), "UTF-8")) { w.write(out.toString()); }
        out.setLength(0);
    }

    static void node(TechTree.TechNode n) throws Exception {
        out.append("{\"content\":"); str(n.content.name);
        out.append(",\"requirements\":"); value(n.requirements, 1, new HashSet<>());
        out.append(",\"objectives\":"); value(n.objectives, 1, new HashSet<>());
        out.append(",\"children\":[");
        for (int i = 0; i < n.children.size; i++) { if (i > 0) out.append(','); node(n.children.get(i)); }
        out.append("]}");
    }

    public static void main(String[] args) throws Exception {
        File dir = new File(args[0]);
        Throwable[] error = {null};
        new HeadlessApplication(new ApplicationListener() {
            public void init() {
                try {
                    Core.settings.setDataDirectory(Core.files.absolute(dir.getAbsolutePath() + "/data"));
                    Vars.headless = true;
                    Vars.net = new Net(null);
                    Vars.tree = new FileTree();
                    Vars.init();
                    Vars.content.createBaseContent();
                    Vars.content.init();
                    for (ContentType type : ContentType.all) {
                        Seq<Content> list = Vars.content.getBy(type);
                        if (list.isEmpty()) continue;
                        out.append('[');
                        for (int i = 0; i < list.size; i++) { if (i > 0) out.append(','); value(list.get(i), 0, new HashSet<>()); }
                        out.append(']');
                        System.out.println(type.name() + " " + list.size);
                        write(dir, type.name() + ".json");
                    }
                    out.append('[');
                    for (int i = 0; i < TechTree.roots.size; i++) { if (i > 0) out.append(','); node(TechTree.roots.get(i)); }
                    out.append(']');
                    write(dir, "techtree.json");
                } catch (Throwable t) { error[0] = t; }
                Core.app.exit();
            }
        }, t -> error[0] = t);
        while (error[0] == null && !new File(dir, "techtree.json").exists()) Thread.sleep(200);
        Thread.sleep(500);
        if (error[0] != null) { error[0].printStackTrace(); System.exit(1); }
        System.exit(0);
    }
}
