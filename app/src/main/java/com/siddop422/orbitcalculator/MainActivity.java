package com.siddop422.orbitcalculator;

import android.app.Activity;
import android.os.Bundle;
import android.graphics.*;
import android.view.*;
import java.math.BigDecimal;
import java.util.*;

public final class MainActivity extends Activity {
  @Override public void onCreate(Bundle b) {
    super.onCreate(b);
    getWindow().setStatusBarColor(Color.rgb(12,18,29));
    getWindow().setNavigationBarColor(Color.rgb(12,18,29));
    setContentView(new CalcView());
  }

  final class CalcView extends View {
    final Paint p = new Paint(3);
    final String[] labels={"sin","cos","tan","√","x²","1/x","ln","log","π","(",")","^","%","CE","C","⌫","7","8","9","÷","4","5","6","×","1","2","3","−","±","0",".","+"};
    final String[] actions={"sin","cos","tan","sqrt","square","inverse","ln","log","pi","open","close","power","percent","ce","clear","backspace","7","8","9","divide","4","5","6","multiply","1","2","3","subtract","sign","0","dot","add"};
    final RectF[] rects=new RectF[33];
    String expr="",result="",previous="";
    boolean evaluated=false,error=false;
    int down=-1, hover=-1;
    float d,left,right,gridTop,cellW,cellH,gap,eqTop,displayBottom;
    CalcView(){super(MainActivity.this);d=getResources().getDisplayMetrics().density;setLayerType(View.LAYER_TYPE_SOFTWARE,null);setClickable(true);for(int i=0;i<33;i++)rects[i]=new RectF();}
    float dp(float v){return v*d;}
    int col(int r,int g,int b){return Color.rgb(r,g,b);}
    int mix(int a,int b,int n){float t=n/100f;return Color.rgb((int)(Color.red(a)*(1-t)+Color.red(b)*t),(int)(Color.green(a)*(1-t)+Color.green(b)*t),(int)(Color.blue(a)*(1-t)+Color.blue(b)*t));}
    void round(Canvas c,RectF r,int fill,int edge,float radius){
      p.setStyle(Paint.Style.FILL);p.setShader(null);p.setColor(fill);c.drawRoundRect(r,radius,radius,p);
      p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(1));p.setColor(edge);c.drawRoundRect(r,radius,radius,p);p.setStyle(Paint.Style.FILL);
    }
    void txt(Canvas c,String s,float x,float y,float size,int color,boolean bold,Paint.Align align){
      p.setShader(null);p.setStyle(Paint.Style.FILL);p.setColor(color);p.setTextSize(size);p.setTypeface(Typeface.create("sans-serif",bold?1:0));p.setTextAlign(align);
      Paint.FontMetrics f=p.getFontMetrics();c.drawText(s,x,y-(f.ascent+f.descent)/2,p);
    }
    void fitted(Canvas c,String s,float x,float y,float size,int color){
      p.setTextSize(size);p.setTypeface(Typeface.create("sans-serif",1));float max=x-left-dp(14);
      while(p.measureText(s)>max&&size>dp(13)){size-=dp(1);p.setTextSize(size);}
      txt(c,s,x,y,size,color,true,Paint.Align.RIGHT);
    }
    void raised(Canvas c,RectF r,int fill,int edge,boolean pressed){
      RectF sh=new RectF(r);sh.offset(0,dp(4));round(c,sh,col(4,8,15),col(4,8,15),dp(10));
      RectF f=new RectF(r);if(pressed)f.offset(0,dp(2));round(c,f,fill,edge,dp(10));
      p.setStyle(Paint.Style.STROKE);p.setStrokeWidth(dp(1));p.setColor(mix(fill,Color.WHITE,22));c.drawLine(f.left+dp(10),f.top+dp(2),f.right-dp(10),f.top+dp(2),p);p.setStyle(Paint.Style.FILL);
    }
    @Override protected void onDraw(Canvas c){
      super.onDraw(c);float w=getWidth(),h=getHeight();if(w<=0||h<=0)return;
      left=dp(21);right=w-left;displayBottom=dp(183);gridTop=dp(198);eqTop=h-dp(79);gap=dp(8);
      cellW=(right-left-gap*3)/4;cellH=(eqTop-dp(13)-gridTop-gap*7)/8;
      c.drawColor(col(12,18,29));round(c,new RectF(dp(8),dp(8),w-dp(8),h-dp(8)),col(17,25,39),col(38,52,75),dp(20));
      p.setShader(new LinearGradient(dp(23),dp(18),dp(53),dp(50),col(71,241,236),col(12,119,159),Shader.TileMode.CLAMP));
      c.drawCircle(dp(38),dp(31),dp(15),p);p.setShader(null);
      txt(c,"ORBIT 3D CALCULATOR",dp(65),dp(34),dp(17),col(238,246,255),true,Paint.Align.LEFT);
      txt(c,"PRECISION  •  SCIENTIFIC  •  OFFLINE",dp(66),dp(53),dp(8),col(112,137,168),false,Paint.Align.LEFT);
      round(c,new RectF(left,dp(73),right,displayBottom+dp(4)),col(5,9,16),col(5,9,16),dp(15));
      round(c,new RectF(left,dp(69),right,displayBottom),col(7,13,23),col(43,61,86),dp(15));
      String hint=evaluated&&!previous.isEmpty()?previous+" =":(expr.isEmpty()?"READY":expr);
      String shown=error?"Math error":(evaluated?result:(expr.isEmpty()?"0":expr));
      fitted(c,hint,right-dp(17),dp(94),dp(10),col(118,148,181));
      fitted(c,shown,right-dp(17),dp(151),dp(30),error?col(255,126,143):col(240,248,255));
      for(int i=0;i<32;i++){
        int row=i/4,cc=i%4;float x=left+cc*(cellW+gap),y=gridTop+row*(cellH+gap);
        RectF r=rects[i];r.set(x,y,x+cellW,y+cellH);
        int fill=col(39,52,74),edge=col(62,80,108),fg=col(234,241,252);
        if(i<12){fill=col(36,48,74);edge=col(69,88,133);fg=col(158,190,255);}
        else if(i>=12&&i<16){fill=col(48,50,68);edge=col(83,86,112);fg=col(255,174,185);}
        else if(i%4==3){fill=col(39,53,78);edge=col(77,105,145);fg=col(110,224,237);}
        if(i==hover)fill=mix(fill,col(101,132,173),22);if(i==down)fill=mix(fill,Color.BLACK,25);
        raised(c,r,fill,edge,i==down);txt(c,labels[i],r.centerX(),r.centerY()+dp(1),dp(15),fg,true,Paint.Align.CENTER);
      }
      rects[32].set(left,eqTop,right,h-dp(25));raised(c,rects[32],down==32?col(13,105,128):(hover==32?col(34,178,190):col(22,145,165)),col(83,221,225),down==32);
      txt(c,"=",rects[32].centerX(),rects[32].centerY(),dp(21),Color.WHITE,true,Paint.Align.CENTER);
      txt(c,"RAD",left+dp(2),h-dp(12),dp(8),col(89,111,140),true,Paint.Align.LEFT);
      txt(c,"TAP KEYS TO CALCULATE",(left+right)/2,h-dp(12),dp(8),col(89,111,140),false,Paint.Align.CENTER);
      txt(c,"ORBIT",right-dp(2),h-dp(12),dp(8),col(89,111,140),true,Paint.Align.RIGHT);
    }
    int hit(float x,float y){for(int i=0;i<33;i++)if(rects[i].contains(x,y))return i;return -1;}
    @Override public boolean onTouchEvent(MotionEvent e){
      int a=e.getActionMasked();float x=e.getX(),y=e.getY();
      if(a==MotionEvent.ACTION_DOWN){down=hit(x,y);hover=down;invalidate();return true;}
      if(a==MotionEvent.ACTION_MOVE){hover=hit(x,y);invalidate();return true;}
      if(a==MotionEvent.ACTION_UP){int t=hit(x,y);if(t>=0&&t==down)act(t==32?"equals":actions[t]);down=-1;invalidate();performClick();return true;}
      if(a==MotionEvent.ACTION_CANCEL){down=-1;invalidate();return true;}return true;
    }
    @Override public boolean performClick(){super.performClick();return true;}
    void append(String s,boolean digit){if(evaluated&&(digit||error))expr="";evaluated=false;error=false;result="";expr+=s;}
    void act(String a){
      if(a.length()==1&&a.charAt(0)>='0'&&a.charAt(0)<='9')append(a,true);
      else switch(a){
        case "dot":append(".",true);break;case "pi":append("pi",true);break;
        case "add":append("+",false);break;case "subtract":append("-",false);break;
        case "multiply":append("*",false);break;case "divide":append("/",false);break;
        case "power":append("^",false);break;case "open":append("(",false);break;
        case "close":append(")",false);break;case "percent":append("%",false);break;
        case "square":append("^2",false);break;
        case "sin":case "cos":case "tan":case "sqrt":case "ln":case "log":
          evaluated=false;error=false;result="";expr=a+"("+expr+")";break;
        case "inverse":evaluated=false;error=false;result="";expr="1/("+expr+")";break;
        case "sign":evaluated=false;error=false;result="";expr=expr.isEmpty()?"-":expr+"*(-1)";break;
        case "ce":if(evaluated)expr="";else if(!expr.isEmpty())expr=expr.substring(0,expr.length()-1);evaluated=false;error=false;result="";break;
        case "clear":expr="";result="";previous="";evaluated=false;error=false;break;
        case "backspace":if(evaluated||error){expr="";result="";evaluated=false;error=false;}else if(!expr.isEmpty())expr=expr.substring(0,expr.length()-1);break;
        case "equals":if(!expr.isEmpty()){try{double v=new Parser(expr).eval();previous=expr;result=BigDecimal.valueOf(v).stripTrailingZeros().toString();expr=result;evaluated=true;error=false;}catch(RuntimeException ex){previous=expr;result="Math error";evaluated=true;error=true;}}break;
      }invalidate();
    }
  }

  static final class Parser {
    final String s;int i=0;Parser(String s){this.s=s;}
    double eval(){double v=expr();ws();if(i!=s.length()||!Double.isFinite(v))throw new IllegalArgumentException();return v;}
    void ws(){while(i<s.length()&&Character.isWhitespace(s.charAt(i)))i++;}
    boolean eat(char c){ws();if(i<s.length()&&s.charAt(i)==c){i++;return true;}return false;}
    void need(char c){if(!eat(c))throw new IllegalArgumentException();}
    double expr(){double v=term();for(;;){if(eat('+'))v+=term();else if(eat('-'))v-=term();else return v;}}
    double term(){double v=unary();for(;;){if(eat('*'))v*=unary();else if(eat('/')){double d=unary();if(Math.abs(d)<1e-15)throw new IllegalArgumentException();v/=d;}else return v;}}
    double unary(){if(eat('+'))return unary();if(eat('-'))return -unary();return power();}
    double power(){double v=primary();if(eat('^'))v=Math.pow(v,unary());if(!Double.isFinite(v))throw new IllegalArgumentException();return v;}
    double primary(){
      ws();if(eat('(')){double v=expr();need(')');return percent(v);}
      if(i<s.length()&&(Character.isDigit(s.charAt(i))||s.charAt(i)=='.')){int st=i;while(i<s.length()&&(Character.isDigit(s.charAt(i))||s.charAt(i)=='.'))i++;return percent(Double.parseDouble(s.substring(st,i)));}
      if(i<s.length()&&Character.isLetter(s.charAt(i))){int st=i;while(i<s.length()&&Character.isLetter(s.charAt(i)))i++;String n=s.substring(st,i).toLowerCase(Locale.US);if(n.equals("pi"))return Math.PI;if(n.equals("e"))return Math.E;need('(');double x=expr();need(')');switch(n){case "sin":return Math.sin(x);case "cos":return Math.cos(x);case "tan":return Math.tan(x);case "sqrt":if(x<0)throw new IllegalArgumentException();return Math.sqrt(x);case "ln":if(x<=0)throw new IllegalArgumentException();return Math.log(x);case "log":if(x<=0)throw new IllegalArgumentException();return Math.log10(x);default:throw new IllegalArgumentException();}}
      throw new IllegalArgumentException();
    }
    double percent(double x){return eat('%')?x/100d:x;}
  }
}
