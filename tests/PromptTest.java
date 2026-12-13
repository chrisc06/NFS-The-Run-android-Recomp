// Run with the compiled Android classes on the classpath. No device or game files needed.
// javac -cp android-game/out/classes -d out/tests tests/PromptTest.java
// java -cp "out/tests;android-game/out/classes" local.nfs.run.PromptTest
package local.nfs.run;

import java.util.Arrays;
import local.nfs.run.RunActivity.Prompt;

public final class PromptTest {
    private static final int[] frame = new int[410 * 230];
    private static final int[] patch = new int[56 * 28];

    private static void expect(String scene, int expected) {
        int actual = Prompt.screen(frame, patch);
        if (actual != expected) {
            throw new AssertionError(scene + " expected " + expected + ", got " + actual);
        }
    }

    private static void icon(int color, int radius) {
        for (int y = -radius; y <= radius; y++) {
            for (int x = -radius; x <= radius; x++) {
                if (x*x + y*y <= radius*radius) frame[(182+y)*410 + 211+x] = color;
            }
        }
    }

    public static void main(String[] args) {
        expect("empty scene", 0);
        // Faint gauge with an orange label in its tick region.
        for(int i=0;i<16;i++) {
            double angle=i*Math.PI/16;
            int x=346+(int)Math.round(24*Math.cos(angle));
            int y=179+(int)Math.round(24*Math.sin(angle));
            frame[y*410+x]=-1;
        }
        Arrays.fill(frame, 173*410+335, 173*410+349, -1);
        for(int y=161;y<165;y++) Arrays.fill(frame, y*410+360, y*410+370, 0xFFDD540A);
        expect("faint speedometer", Prompt.DRIVE);
        for(int y=23;y<30;y++) Arrays.fill(frame, y*410+200, y*410+216, 0xFFDD540A);
        expect("map position and next location", 0);
        for(int y=172;y<176;y++) Arrays.fill(frame, y*410+335, y*410+349, -1);
        expect("clear gauge despite orange scenery", Prompt.DRIVE_CONFIRMED);
        Arrays.fill(frame, 0);
        Arrays.fill(frame, 17*410+44, 17*410+84, 0xFFDD540A);
        expect("menu heading", Prompt.MENU);
        icon(0xFF2645D8, 6);
        expect("tap during orange flash", Prompt.BLUE);
        icon(0xFFDD2525, 6);
        expect("swipe during orange flash", Prompt.RED);
        icon(0xFF2645D8, 11);
        expect("broad blue menu background", Prompt.MENU);
        Arrays.fill(frame, 0);
        icon(0xFFDD2525, 11);
        expect("red bodywork", 0);
        Arrays.fill(frame, 0);
        for (int y = 175; y < 189; y++) {
            Arrays.fill(frame, y*410+203, y*410+213, -1);
            Arrays.fill(frame, y*410+222, y*410+232, -1);
        }
        expect("two pedals", Prompt.BOTH);

        Arrays.fill(frame, 0);
        for (int y = 149; y < 154; y++) Arrays.fill(frame, y*410+188, y*410+221, 0xFFB96823);
        expect("amber highlight without title", 0);
        for (int y = 88; y < 126; y++) {
            Arrays.fill(frame, y*410+76, y*410+106, 0xFF626262);
            Arrays.fill(frame, y*410+274, y*410+304, 0xFF626262);
        }
        expect("retry selected", Prompt.MENU);
        Arrays.fill(frame, 148*410, 165*410, 0);
        expect("title without a selection", 0);
        for (int y = 159; y < 163; y++) Arrays.fill(frame, y*410+186, y*410+224, 0xFFB96823);
        expect("quit selected", Prompt.MENU);
        Arrays.fill(frame, 78*410, 136*410, 0xFFE0E0E0);
        expect("bright scenery with amber lights", 0);
    }
}
