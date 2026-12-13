import android.media.MediaExtractor;
import android.media.MediaMetadataRetriever;
import android.media.MediaFormat;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import java.nio.ByteBuffer;
import java.security.MessageDigest;
import java.io.FileInputStream;

/** Device-side export audit. Run with app_process, passing the path of a test export. */
public class Inspect {
    public static void main(String[] args) throws Exception {
        if (args.length == 0) {
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inSampleSize = 2;
            BitmapFactory.decodeStream(System.in,null,opts).compress(Bitmap.CompressFormat.JPEG, 92, System.out);
            return;
        }
        try (FileInputStream file = new FileInputStream(args[0])) {
            if (args.length > 1) {
                try (MediaMetadataRetriever r = new MediaMetadataRetriever()) {
                    r.setDataSource(new android.media.MediaDataSource() {
                        public int readAt(long at, byte[] b, int off, int n) throws java.io.IOException {
                            return file.getChannel().read(ByteBuffer.wrap(b,off,n),at);
                        }
                        public long getSize() throws java.io.IOException { return file.getChannel().size(); }
                        public void close() {}
                    });
                    r.getScaledFrameAtTime(Long.parseLong(args[1]), MediaMetadataRetriever.OPTION_CLOSEST,
                        800,480).compress(Bitmap.CompressFormat.JPEG, 94, System.out);
                }
                return;
            }
            MediaExtractor ex = new MediaExtractor();
            ex.setDataSource(file.getFD());
            ByteBuffer data = ByteBuffer.allocateDirect(4<<20);
            for (int i=0; i<ex.getTrackCount(); i++) {
                MediaFormat f = ex.getTrackFormat(i);
                boolean audio = f.getString("mime").startsWith("audio/");
                MessageDigest hash = MessageDigest.getInstance("SHA-256");
                ex.selectTrack(i);
                ex.seekTo(0, MediaExtractor.SEEK_TO_PREVIOUS_SYNC);
                long first=ex.getSampleTime(), last=-1, gaps=0;
                int count=0;
                while(ex.getSampleTime()>=0) {
                    if (audio) {
                        data.clear();
                        data.limit(ex.readSampleData(data,0));
                        hash.update(data);
                    }
                    if (ex.getSampleTime()<=last) gaps++;
                    last=ex.getSampleTime();
                    count++;
                    if (!ex.advance()) break;
                }
                System.out.printf("%s packets=%d first=%d last=%d nonIncreasing=%d%n", f, count, first, last, gaps);
                if (audio) {
                    for (byte b : hash.digest()) System.out.printf("%02x",b&255);
                    System.out.println();
                }
                ex.unselectTrack(i);
            }
            ex.release();
        }
    }
}
