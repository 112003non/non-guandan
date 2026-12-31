// Features describing one possible answer to a play.
#include "team.hpp"
#include <algorithm>

namespace gd {
Reply replyFeatures(const Table& t,const Hand& h,const Choice& c) {
    const auto& m=c.move;
    const int mate=partner(t.turn), next=t.next(t.turn);
    const bool lead=t.leader<0, ally=t.leader==mate;
    const int up=t.left[t.turn^3], down=t.left[t.turn^1];
    const bool danger=(up && up<=4) || (down && down<=4);
    const bool assist=t.left[mate] && t.left[mate]<=5;
    const bool nextOut=next!=mate && t.left[next]<=3;
    const bool doneMate=t.left[mate]==0;
    const float powerCost=m.kind>=Straight && !m.bomb() ? m.key/14.f : power(m.key,t.level)/17.f;
    Reply x{};
    x[0]=c.prior;
    x[1]=c.prior*lead;
    x[2]=c.prior*ally;
    x[3]=c.prior*danger;
    x[4]=c.prior*assist;
    x[5]=c.prior*(h.n<=7);
    if (!m.n) {
        x[6]=1; x[7]=ally; x[8]=ally && assist; x[9]=ally && doneMate;
        x[10]=t.leader>=0 && !t.left[t.leader]; x[11]=danger; x[12]=nextOut;
        x[13]=assist; x[14]=doneMate; x[15]=h.n<=7;
        x[16]=t.passes; x[17]=t.top.bomb(); x[18]=t.top.n==1;
        x[19]=t.top.strength(t.level)/(t.top.bomb()?700.f:17.f);
        x[20]=ally && danger;
        return x;
    }
    int w=m.count(wild(t.level));
    x[21]=powerCost; x[22]=lead*powerCost; x[23]=nextOut*powerCost;
    x[24]=w; x[25]=w*danger; x[26]=w*(h.n<8);
    x[27]=m.bomb(); x[28]=lead && m.bomb(); x[29]=danger && m.bomb();
    x[30]=m.bomb() && t.leader>=0 && !t.left[t.leader];
    x[31]=m.bomb() && ally; x[32]=m.bomb() && h.n<=10;
    x[33]=m.n; x[34]=h.n-m.n==1; x[35]=h.n-m.n==2;
    x[36]=lead && m.n==1; x[37]=lead && m.n==2;
    x[38]=lead && m.kind==Straight;
    x[39]=m.kind==FullHouse ? power(m.aux,t.level)/17.f : 0;
    x[40]=m.n==t.left[mate]; x[41]=x[40]*powerCost;
    x[42]=next!=mate && m.n==t.left[next]; x[43]=x[42]*powerCost;
    Hand rest=h;
    rest.apply(m);
    for (int r=2; r<=16; ++r) {
        int n=rest.rank[r]-(r==t.level ? rest.count[wild(t.level)] : 0);
        x[44]+=n==1 && power(r,t.level)<12;
        x[45]+=n==2;
        x[46]+=n==3;
        x[47]+=n>=4;
        x[48]+=n && power(r,t.level)>=14;
        x[49]+=n==1 && power(r,t.level)<9;
    }
    x[50]=x[44]*(rest.n<=7);
    x[51]=m.bomb() && assist;
    return x;
}
}
