import static de.lichtwerk.atelier.EditorMathKt.*;

// Run with assertions enabled against the compiled Android Kotlin classes.
class EditorTest {
    public static void main(String[] args) {
        assert precisionFactor(0)==1 && precisionFactor(24)==1;
        assert precisionFactor(-64)==3 && precisionFactor(64)==3;
        assert precisionFactor(300)==10;
        for (long duration : new long[]{8140000L, 3600000000L, 14400000000L}) {
            assert timeAt(duration,0,1000000)==0;
            assert timeAt(duration,500000,1000000)==duration/2;
            assert timeAt(duration,1000000,1000000)==duration;
        }
        assert anchor(1000,400,200,.5f,1,2)==.5f;
        assert anchor(1000,1000,0,.5f,1,2)==0;
        assert anchor(1000,1000,1000,.5f,1,2)==1;
        for(int x=0;x<=1000;x+=10) {
            float a=anchor(1000,1000,x,.5f,1,2);
            assert Math.abs(a-x/1000f)<.00001f;
            float b=anchor(1000,1000,x,a,2,4);
            assert Math.abs(4*x-3000*b-x)<.001f;
            assert anchor(1000,1000,x,b,4,1)==.5f;
        }
        System.out.println("Zoom, precision and timeline tests passed");
    }
}
