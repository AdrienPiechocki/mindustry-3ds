import arc.*; import arc.backend.headless.*; import arc.files.Fi;
import mindustry.*; import mindustry.core.*; import mindustry.io.SaveIO; import mindustry.net.Net; import mindustry.type.Sector;
import mindustry.content.Planets; import mindustry.maps.*;
import static mindustry.Vars.*;

public class Gen implements ApplicationListener {
    static String[] args;
    public static void main(String[] a){
        args = a;
        Vars.platform = new Platform(){};
        Vars.net = new Net(platform.getNet());
        new HeadlessApplication(new Gen(), t -> { t.printStackTrace(); System.exit(1); });
    }
    @Override public void init(){
        Core.settings.setDataDirectory(Core.files.local("config"));
        loadLocales = false; headless = true;
        Vars.loadSettings(); Vars.init();
        mindustry.core.UI.loadColors();
        mindustry.ui.Fonts.loadContentIconsHeadless();
        content.createBaseContent(); content.init();
        bases.load();
        Core.app.addListener(logic = new Logic());
        Core.app.addListener(netServer = new NetServer());
        Core.app.post(this::run);
    }
    void run(){
        try{
            for(String a : new Fi("attack.txt").readString().trim().split("\\s+")) Planets.serpulo.sectors.get(Integer.parseInt(a)).generateEnemyBase = true;
            if(args.length == 0){
                for(Sector s : Planets.serpulo.sectors){
                    StringBuilder near = new StringBuilder();
                    for(Sector n : s.near()) near.append(n.id).append(',');
                    System.out.println("S " + s.id + " " + (s.preset == null ? "-" : s.preset.name) + " " + s.threat + " " + (s.hasEnemyBase() ? 1 : 0) + " " + s.getSize() + " " + near);
                }
            }else for(String id : args){
                Sector s = Planets.serpulo.sectors.get(Integer.parseInt(id));
                logic.reset();
                world.loadSector(s);
                state.rules.sector = s;
                SaveIO.write(new Fi("sector" + id + ".msav"));
                System.out.println("wrote " + id + " " + world.width() + " waves " + state.rules.waves + " attack " + state.rules.attackMode + " win " + state.rules.winWave);
            }
        }catch(Throwable t){ t.printStackTrace(); System.exit(1); }
        System.exit(0);
    }
}
