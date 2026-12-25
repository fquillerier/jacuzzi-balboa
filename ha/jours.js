  // 30 jours et 1 an (carte de Home Assistant) : un point par jour, bande mini-maxi, moyenne, et heures de chauffe dessous.
  var TUILES=['hMin','hMax','hRate','hKwh','hHrs','hEur'];
  function sansTuiles(){ TUILES.forEach(function(i){ $(i).textContent='--'; }); }
  function fr1(x){ return x.toFixed(1).replace('.',','); }
  function dessinerJours(D,svg){
    var W=320, L=30, R=6, T=8, yb=100, n=GR.h/24, x0=D.now-GR.h*3600, X=function(t){ return L+(W-L-R)*(t-x0)/(GR.h*3600); };
    var P=D.jours.filter(function(p){ return p[0]>=x0; });
    if(P.length<2){ svg.innerHTML=''; sansTuiles(); $('histHint').textContent='Pas encore assez de jours pour cette durée. Elle se remplira toute seule.'; return; }
    var bas=Math.min.apply(null,P.map(function(p){ return p[2]; })), haut=Math.max.apply(null,P.map(function(p){ return p[3]; }));
    var mn=Math.floor(bas), mx=Math.max(mn+2,Math.ceil(haut)), Y=function(v){ return T+(yb-T)*(1-(v-mn)/(mx-mn)); }, o='';
    [mn,(mn+mx)/2,mx].forEach(function(v){ var y=Y(v).toFixed(1); o+='<line class="ch-grid" x1="'+L+'" x2="'+(W-R)+'" y1="'+y+'" y2="'+y+'"/><text class="ch-txt" x="'+(L-4)+'" y="'+y+'" text-anchor="end" dominant-baseline="middle">'+(Math.round(v*10)/10)+'°</text>'; });
    // barres : par jour sur 30 jours, par mois sur 1 an
    var an=n>60, B={}, finJour=function(p){ var d=new Date(p[0]*1000); d.setDate(d.getDate()+1); return d/1000; };
    P.forEach(function(p){ var d=new Date(p[0]*1000), k=an?d.getFullYear()*12+d.getMonth():p[0]; if(!B[k]) B[k]={t:p[0],h:0,d:d}; B[k].h+=p[4]; B[k].fin=finJour(p); });
    var K=Object.keys(B).map(function(k){ return B[k]; }), hm=Math.max.apply(null,K.map(function(b){ return b.h; }))||1;
    K.forEach(function(b){
      var xa=X(b.t)+.8, xb=Math.min(W-R,X(b.fin)-.8), h=22*b.h/hm, xm=(xa+xb)/2;
      if(b.h) o+='<rect class="ch-jour" x="'+xa.toFixed(1)+'" y="'+(128-h).toFixed(1)+'" width="'+Math.max(1,xb-xa).toFixed(1)+'" height="'+h.toFixed(1)+'" rx="1"/>';
      var lab=an?(b.d.getMonth()%2?'':b.d.toLocaleDateString('fr-FR',{month:'short'})):(Math.round((D.now-b.t)/86400)%6===3?b.d.getDate()+'/'+p2(b.d.getMonth()+1):'');
      if(lab && xm>L+8 && xm<W-12) o+='<text class="ch-txt" x="'+xm.toFixed(1)+'" y="142" text-anchor="middle">'+lab+'</text>';
    });
    // jours sans mesure : la courbe s'interrompt
    var S1=[[]]; P.forEach(function(p,i){ if(i && p[0]-P[i-1][0]>2.5*86400) S1.push([]); S1[S1.length-1].push(p); });
    var pt=function(j){ return function(p){ return X(p[0]+43200).toFixed(1)+','+Y(p[j]).toFixed(1); }; };
    S1.forEach(function(s){ o+='<polygon class="ch-band" points="'+s.map(pt(3)).concat(s.slice().reverse().map(pt(2))).join(' ')+'"/><polyline class="ch-line" style="stroke-width:1.4" points="'+s.map(pt(1)).join(' ')+'"/>'; });
    svg.innerHTML=o;
    $('histHint').textContent='bande : mini et maxi du jour · trait : moyenne · orange : heures de chauffe par '+(an?'mois':'jour');
    var h=P.reduce(function(s,p){ return s+p[4]; },0), per='sur '+(an?'1 an':'30 jours');
    $('hMin').textContent=fr1(bas)+'°'; $('hMax').textContent=fr1(haut)+'°'; $('hRate').textContent=D.vitesse?'+'+fr1(D.vitesse)+'°/h':'--';
    $('hHrs').textContent=fr1(h)+' h'; $('hKwh').textContent=fr1(h*heatKw())+' kWh'; $('hKwhSub').textContent=per;
    $('hEur').textContent=(h*heatKw()*kwhPrix()).toFixed(2).replace('.',',')+' €'; $('hEurSub').textContent=per+' · '+kwhPrix().toFixed(2).replace('.',',')+' €/kWh';
  }
  $('hRe').onclick=function(){ GR.err=false; drawChart(); loadHistory(); };
