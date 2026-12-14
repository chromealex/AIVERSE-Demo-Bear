// Shared scripted input for the controller parity check: forward / turn / run per frame (60 fps).
export function inputAt(frame){
 const t=frame/60
 const seed=+(process.env.SEED||0),seg=Math.floor(t/2.5)+seed*1000,k=(seg*2654435761>>>0)%997
 const forward=[1,1,1,.6,1,-.7,1,0,1,1][k%10]
 const turn=[0,0,.4,-.6,0,0,1,-1,0,.2][(k>>3)%10]
 const run=(k%7)<2
 return {forward,turn,run,aim:false}
}
