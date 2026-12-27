// Host-only fixture generator. The device receives a single H.264/AAC MP4.
import java.awt.*;
import java.awt.geom.*;
import java.awt.image.*;
import java.io.*;

public final class TimingClip {
    static final Color INK = new Color(0xf4f5ff), MINT = new Color(0x79e3c1),
        PINK = new Color(0xff89af), DIM = new Color(0x999ebf), TRACK = new Color(0x43445b);
    static void label(Graphics2D g, String text, int x, int y, int size, Color color) {
        g.setFont(new Font("SansSerif",Font.BOLD,size));
        g.setColor(color);
        g.drawString(text,x-g.getFontMetrics().stringWidth(text)/2,y);
    }
    public static void main(String[] args)throws Exception {
        BufferedImage im=new BufferedImage(640,360,BufferedImage.TYPE_3BYTE_BGR);
        DataOutputStream pcm=new DataOutputStream(new BufferedOutputStream(new FileOutputStream(args[0])));
        for(int n=0;n<441000;n++){
            int t=n%88200-44100;
            double v=t>=0 && t<7056 && n<352800 ?
                6000*Math.sin(2*Math.PI*720*t/44100)*Math.min(1,t/220.0)*Math.min(1,(7056-t)/2200.0) : 0;
            pcm.writeShort(Short.reverseBytes((short)v));
        }
        pcm.close();
        for(int frame=0;frame<250;frame++){
            Graphics2D g=im.createGraphics();
            g.setRenderingHint(RenderingHints.KEY_ANTIALIASING,RenderingHints.VALUE_ANTIALIAS_ON);
            g.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING,RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
            g.setPaint(new GradientPaint(0,0,new Color(0x191a2d),640,360,new Color(0x302439)));
            g.fillRect(0,0,640,360);
            for(int y=10;y<360;y+=18) for(int x=13;x<640;x+=18){
                g.setColor(new Color(255,255,255,18)); g.fillRect(x,y,1,1);
            }
            int i=Math.min(4,(frame+25)/50),elapsed=(frame+25)%50;
            boolean flash=elapsed<5 && frame>=25 && frame<200;
            Color accent=(i%2==0?PINK:MINT);
            g.setColor(TRACK);g.setStroke(new BasicStroke(5,BasicStroke.CAP_ROUND,BasicStroke.JOIN_ROUND));
            g.drawOval(236,98,168,168);
            g.setColor(accent);g.drawArc(236,98,168,168,90,-360*elapsed/50);
            if(flash){g.setColor(accent);g.fillOval(247,109,146,146);}
            label(g,i==0?"GO":frame>=225?"OK":""+i,320,211,i==0||frame>=225?69:84,flash?Color.BLACK:INK);
            for(int k=0;k<4;k++) {
                g.setColor(i>k?accent:TRACK);g.fillRoundRect(42+k*141,304,133,6,6,6);
            }
            label(g,"AV  SYNC",94,190,16,DIM);
            label(g,"25  FPS",548,190,16,DIM);
            label(g,"640   /   360",95,342,14,DIM);
            label(g,String.format(java.util.Locale.ROOT,"%05.2f  s",frame/25.0),542,342,15,INK);
            g.dispose();
            System.out.write(((DataBufferByte)im.getRaster().getDataBuffer()).getData());
        }
        System.out.flush();
    }
}
