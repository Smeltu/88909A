#include "vex.h"
#include <iostream>
#include "robot-config.h"
#include "Auton.h"
#include "RobotController.h"
#include <chrono>
#include <vector>
#include <algorithm>
#include "MCL.h"
#include "MCLController.h"

extern Tracker theTracker;
extern MCL theMCL;
extern RobotController Auton;
extern MCLController Auton2;
extern Assist Assistant;

void stopIntake() {
  Assistant.intakeStop();
}

void runIntake() {
  Assistant.intakeFwd();
}

bool distBreak() {
  return theTracker.getY()>42;
}


void restartIntake() {
  Assistant.intakeStop();
  Assistant.toggleSort();
  Assistant.toggleSort();
  Assistant.intakeFwd();
}

void scheduleIntake() {
  Assistant.scheduleIntakeStop();
}

std::vector<double> dists;
bool trackDist() {
  dists.push_back(Distance.objectDistance(inches) + 11.2842);
  return false;
}

double getTrackedDist() {
  sort(dists.begin(),dists.end());
  int startIndex = (dists.size() - 1) / 4;
  int endIndex = (3 * dists.size()) / 4;

  double sum = std::accumulate(dists.begin() + startIndex, dists.begin() + endIndex, 0.0);
  double count = endIndex - startIndex;
  dists.clear();
  if(count == 0) {
    return -1;
  }
  return sum / count;
}

void runLoader() {
  Loader.set(!Loader.value());
}

void scoreMid() {
  Assistant.trapdoorMidScore();
}

int x = 0; // set to time * 10 in ms
bool timeLim() {
  x--;
  return x == -1;
}

bool loaderAndTime() {
  if(x == 45) {
    Loader.set(true);
  }
  return timeLim();
}

void forceBreak() {
  x = 0;
}

void wingAndBreak() {
  forceBreak();
  Wing.set(false);
}

void reverseIntake() {
  Assistant.intakeRev();
}

void scoreLong() {
  Assistant.trapdoorScore();
}

void catchBall() {
  Loader.set(!Loader.value());
  Assistant.intakeStop();
}

void loaderAndBreak() {
  runLoader();
  forceBreak();
}

double maxRoll = 0;
double rollIntegral = 0;
double emaConst = 0.2; //increase if overshoot, decrease if breaking mid barrier
double emaRoll = 0;
bool barrierCrossBreak() {
  double roll = Inertial.roll(degrees);
  emaRoll = emaConst * roll + (1 - emaConst) * emaRoll;
  std::cout<<emaRoll<<std::endl;
  rollIntegral += fabs(emaRoll);
  maxRoll = fmax(maxRoll, emaRoll);
  if(rollIntegral > -350 && emaRoll >= -0.5 && (maxRoll - emaRoll) > 1.8) {
    maxRoll = 0;
    rollIntegral = 0;
    return true;
  }
  return false;
}
/*bool barrierCrossBreak() {
  double roll = Inertial.roll(degrees);
  std::cout<<roll<<std::endl;
  rollIntegral += fabs(roll);
  maxRoll = fmax(maxRoll, roll);

  if(rollIntegral > -340 && roll >= -0.5 && (maxRoll - roll) > 1.8) {
    maxRoll = 0;
    rollIntegral = 0;
    return true;
  }
  return false;
}*/

int stallCount = 0;                                                                    
bool collisionBreak() {                                                                
  double vel = fabs(LeftDrive.velocity(pct)) + fabs(RightDrive.velocity(pct));         
  if(vel < 40) {
    stallCount++;
  } else {
    stallCount = 0;
  }
  if(stallCount >= 30) {
    stallCount = 0;
    return true;
  }
  return false;
}

void matchLoadMacro() {
  double heading = std::round(theTracker.getHeading() / 90.0) * 90;
  Loader.set(true);
  x = 50;
  Auton.DriveStraight(50,heading,40,40,true,timeLim);
  Auton.Output(-15,-15);
  wait(125,msec);
  x = 20;
  Auton.DriveStraight(50,heading,40,40,true,timeLim);
  wait(75,msec);
  for(int i=0;i<1600;i+=10) {
    Auton.Output(15+35*sin(i/50.0),15-35*sin(i/50.0));
    wait(10,msec);
  }
}

void wingMacro(double heading) {
  x = 75;
  Auton.DriveStraight(10,heading,50,30,true,timeLim,forceBreak,7);
  x = 75;
  Auton.DriveStraight(-8,heading+50,40,30,true,timeLim,forceBreak,3.8);
  x = 75;
  Auton.DriveStraight(-30,heading-45,50,30,true,timeLim,wingAndBreak,3); //heading-40
  x = 30;
  Auton.DriveStraight(-30,heading-5,60,30,true,timeLim,forceBreak,4);
  Auton.DriveStraight(-20,heading,100,15,true);
  LeftDrive.stop(brakeType::hold);
  RightDrive.stop(brakeType::hold);
}

void offensive() {
  Auton2.Init(59,24.5,90);
  
  Wing.set(true);
  Assistant.intakeFwd();
  x = 100;
  Auton2.DriveStraight(13,114,100,60,true,timeLim,loaderAndBreak,11.5);//23.
  Auton2.DriveStraight(15,114,60,15,true);
  Auton2.Output(-10,-10);
  wait(50,msec);
  runLoader();
  x = 100;
  Auton2.RotateTo(225,timeLim);
  x = 200; //200;
  Auton2.DriveStraight(-17,225,100,15,true,timeLim);
  scoreMid();
  Assistant.setCounter(22);
  Auton2.Output(-20,-20);
  wait(800,msec);
  scoreMid();
  wait(150,msec);
  x = 200;
  Auton2.DriveStraight(52.1,220,100,15,true,timeLim);
  x = 100;
  Auton2.RotateTo(270,timeLim,runLoader,267);
  Loader.set(true);
  wait(50,msec);
  theMCL.setX(DistanceRight.getDistance() - DistanceRight.dy() + 0.5);
  theMCL.setY(theMCL.getY());
  wait(100,msec);
  x = 25;
  Auton2.DriveArc(24,6.5,true,40,40,timeLim);
  x = 100;
  Auton2.DriveStraight(50,270,33,33,true,timeLim);
  x = 80;
  Loader.set(false);
  Auton2.DriveArc(25,37,false,60,15,timeLim,__null,0,forceBreak,24); // 24 for x
  x = 40;
  Auton2.DriveStraight(-50,270,30,30,true,timeLim);
  Assistant.trapdoorScore();
  Auton2.Output(-30,-30);
  wait(1800,msec);

  Assistant.trapdoorScore();
  double heading = 270;
  wingMacro(heading);
} // DO TIME LIMITING ON OTHER AUTONS TOO

void defensive() { 
  Auton2.Init(85,24.5,90);
  Wing.set(true);
  Assistant.intakeFwd();
  x = 100;
  Auton2.DriveStraight(13,66,100,60,true,timeLim,loaderAndBreak,11.5);//23.
  x = 100;
  Auton2.DriveStraight(15.5,66,80,15,true,timeLim,forceBreak,15);
  x = 50;
  Auton2.DriveStraight(-2.7,66,100,15,true,timeLim);
  runLoader();

  Auton2.RotateTo(135);
  Auton2.DriveStraight(14,135,100,15,true,__null,reverseIntake,10);
  Auton2.Output(10,10);
  wait(350,msec);
  Assistant.intakeFwd();
  Auton2.DriveStraight(-49,140,100,15,true); // run to loader
  x = 75;
  Auton2.RotateTo(270,timeLim);
  runLoader();
  x = 20;
  Auton2.DriveStraight(90,270,100,100,true,timeLim);
  theMCL.setX(144-(DistanceLeft.getDistance()+DistanceLeft.dy()+0.5));
  x = 75;
  Auton2.DriveArc2(120,14.5,true,100,15,timeLim);
  x = 30;
  Auton2.DriveStraight(30,270,30,30,true,timeLim);
  x = 100;
  Auton2.DriveStraight(-27,270,100,15,true,timeLim,forceBreak,26);
  runLoader();
  Auton2.Output(-30,-30);
  Assistant.trapdoorScore();
  wait(1800,msec); // 1600

  Assistant.trapdoorScore();
  wingMacro(270);
}

void soloAWP() {
  Auton2.Init(59,24.5,90);
  Wing.set(true);
  Assistant.intakeFwd();
  x = 100;
  Auton2.DriveStraight(13,114,100,60,true,timeLim,loaderAndBreak,11.5);//23.
  x = 100;
  Auton2.DriveStraight(15.5,114,80,15,true,timeLim,forceBreak,15);
  runLoader();
  x = 150;
  Auton2.DriveArc2(24,27.8,true,100,15,timeLim);
  std::cout<<"dist: "<<DistanceFront.getDistance()<<std::endl;
  Auton2.RotateTo(270);
  theMCL.setX(DistanceRight.getDistance() - DistanceRight.dy() + 0.5);
  wait(20,msec);
  x = 45;
  Auton2.DriveArc2(24,39,false,100,15,timeLim);
  //Auton2.DriveStraight(-11,270,100,15,true,timeLim);
  x = 130;
  Assistant.trapdoorScore();
  runLoader();
  Auton2.DriveStraight(-50,270,20,20,true,timeLim);
  Assistant.trapdoorScore();
  x = 30;
  Auton2.DriveArc2(24,14.3,true,100,15,timeLim);
  x = 70;
  Auton2.DriveArc2(24,14.3,true,70,15,timeLim);
  x = 25;
  Auton2.DriveStraight(30,270,30,30,true,timeLim);

  x = 60;
  Auton2.DriveArc2(24,24.1,false,100,15,timeLim);
  runLoader();
  x = 300;
  Auton2.DriveStraight(-55,225,100,15,true,timeLim);
  scoreMid();
  x = 65;
  Auton2.DriveStraight(-30,225,20,20,true,timeLim);
  scoreMid();
  x = 100;
  Auton2.DriveStraight(21,225,100,15,true,timeLim);
  Auton2.DriveStraight(48,0,100,15,true,__null,runLoader,45.3);
  runLoader();

  Auton2.DriveStraight(29.5,320,100,15,true,__null,stopIntake,8);//28, 310
  x = 100;
  Auton2.DriveStraight(-12,270,100,15,true,timeLim,scoreLong,9);
  if(TrapdoorA.value()) {
    Assistant.trapdoorScore();
  }
  Auton2.Output(-30,-30);
  wait(1800,msec);
  Assistant.trapdoorScore();
}

void offensive2() {
  Auton2.Init(59,24.5,90);
  Wing.set(true);
  Assistant.intakeFwd();
  Auton2.DriveStraight(27.7,120,100,15,true,__null,runLoader,18);
  Auton2.Output(-20,-20);
  wait(100,msec);
  runLoader();
  Auton2.DriveStraight(-34.4,36,100,15,true,__null,stopIntake,8);
  x = 100;
  Auton2.RotateTo(270,timeLim);
  wait(300,msec);
  theMCL.setX(DistanceRight.getDistance() - DistanceRight.dy() + 0.5);
  theMCL.setY(theMCL.getY());
  wait(2000,msec);
  x = 100;
  Auton2.DriveArc2(24,39.5,false,100,15,timeLim);
  scoreLong();
  x = 100;
  Auton2.DriveStraight(-30,270,15,15,true,timeLim);
  Assistant.intakeStop();
  Auton2.StopMotors();
  std::cout<<theMCL.getX()<<" "<<theMCL.getY()<<std::endl;
  wingMacro(270);

  /*Auton.Init(59,24.5,90);
  theMCL.Start();
  Wing.set(true);
  Assistant.intakeFwd();
  Auton.DriveStraight(21.7,125,100,15,true,__null,runLoader,15.5);
  Auton.DriveStraight(33.4,218,100,15,true,__null,stopIntake,8); //31.5

  x = 75;
  std::cout<<theMCL.getX(false)<<std::endl;
  Auton.DriveStraight(-10,270,100,15,true,timeLim);
  Auton.Output(-20,-20);
  Assistant.trapdoorScore();
  wait(1800,msec);
  Assistant.trapdoorScore();
  
  wingMacro(270);*/
}

void defensive2() {
  Auton.Init(144-59,24.5,90);
  theMCL.Start();
  Wing.set(true);
  Assistant.intakeFwd();
  Auton.DriveStraight(27.5,55,100,15,true,__null,runLoader,24);
  Auton.Output(-35,-35);
  wait(150,msec);
  runLoader();
  Auton.DriveStraight(30.5,330,100,15,true,__null,stopIntake,8);
  runLoader();
  Loader.set(false);
  x = 75;
  std::cout<<theMCL.getX(false)<<std::endl;
  Auton.DriveStraight(-11,270,100,15,true,timeLim);
  Auton.Output(-20,-20);
  Assistant.trapdoorScore();
  wait(1700,msec);
  Assistant.trapdoorScore();
  
  double heading = 270;
  x = 125;
  Auton.DriveStraight(11.6,heading,50,30,true,timeLim,forceBreak,5.5);
  x = 125;
  Auton.DriveStraight(-8,heading+52,40,30,true,timeLim,forceBreak,1.5); // 5, 52
  x = 75;
  Auton.DriveStraight(-30,heading-45,50,30,true,timeLim,wingAndBreak,3); //heading-40
  x = 30;
  Auton.DriveStraight(-29,heading-5,60,30,true,timeLim,forceBreak,4); // 30
  Auton.DriveStraight(-20,heading,100,15,true);
  LeftDrive.stop(brakeType::hold);
  RightDrive.stop(brakeType::hold);

  /*Auton.DriveStraight(25.6,55,100,15,true,__null,runLoader,16);
  Auton.DriveStraight(28.2,320,100,15,true,__null,stopIntake,8);
  runLoader();
  x = 75;
  std::cout<<theMCL.getX(false)<<std::endl;
  Auton.DriveStraight(-11,270,100,15,true,timeLim);
  Auton.Output(-20,-20);
  Assistant.trapdoorScore();
  wait(1800,msec);
  Assistant.trapdoorScore();
  wingMacro(270);*/
}

void soloAWP2() {
  
}

void skills() {
  
  /*Auton2.Init(59,24.5,90);
  Assistant.intakeFwd();
  x = 150;
  Auton2.DriveStraight(26.5,125,90,15,true,timeLim); // 25.9 aiaiai
  wait(100,msec);
  Auton2.RotateTo(225);
  x = 150;
  Auton2.DriveStraight(-21,225,80,15,true,timeLim);

  // score mid goal
  Auton.Output(-15,-15);
  wait(250,msec);
  scoreMid();
  Assistant.setCounter(50);
  wait(750,msec);
  Assistant.resetTrapdoor();
  Assistant.trapdoorScore();
  wait(120,msec);
  Auton2.DriveStraight(51,220,100,15,true);
  x = 100;
  runLoader();
  Auton2.DriveStraight(10,270,100,15,true,timeLim);
  matchLoadMacro();

  // drive corridor
  Auton2.DriveStraight(-6,270,100,15,true,__null,runLoader,3);
  Assistant.intakeStop();
  x = 160;
  Auton2.DriveStraight(21,135,100,15,true,timeLim,forceBreak,17.5);
  x = 300;
  Auton2.DriveArc2(11,theMCL.getY()+58,true,100,15,timeLim,forceBreak,54);
  //Auton2.DriveStraight(66,88,100,15,true,timeLim,forceBreak,60);
  x = 80;
  Auton2.DriveStraight(13,76,100,15,true,timeLim,forceBreak,11);
  x = 80;
  Auton2.DriveStraight(7,58,80,15,false,timeLim,forceBreak,5);
  x = 100;
  Auton2.DriveArc2(24.3,115,true,100,15,timeLim);
  Auton2.RotateTo(90);
  Auton2.DriveStraight(-11,90,100,15,true);
  Auton2.Output(-15,-15);
  wait(300,msec);
  Assistant.trapdoorScore();
  wait(2400,msec);
  Assistant.resetTrapdoor();*/

  // end pt. 1, match load: pos is 24, 102.3
  // COMMENT THIS OUT FOR NONSEGMENT
  Auton2.Init(24.3,102.3,90);
  wait(2000,msec);
  std::cout<<theMCL.getX()<<" "<<theMCL.getY()<<std::endl;

  x = 100;
  Loader.set(true);
  Auton2.DriveArc2(24.3,118.8,true,100,15,timeLim); // 24.3 to acc for wall being out?
  Assistant.intakeStop();
  Assistant.intakeFwd();
  matchLoadMacro();
  x = 50;
  Auton2.DriveStraight(-6,90,100,15,true,timeLim,forceBreak,3);
  x = 100;
  Auton2.DriveArc2(24.5,theMCL.getY()-15,false,100,15,timeLim);
  x = 75;
  Auton2.DriveStraight(-8,90,100,15,true,timeLim,forceBreak,7);

  Assistant.intakeStop();
  Auton2.Output(-20,-20);
  wait(400,msec);
  Assistant.trapdoorScore();
  wait(2400,msec);
  Assistant.resetTrapdoor();
  runLoader();
  x = 100;
  Assistant.intakeStop();
  Auton2.DriveStraight(7,80,80,15,true,timeLim,forceBreak,5);
  x = 150;
  Auton2.DriveStraight(20,60,80,15,true,timeLim,forceBreak,15);
  x = 150;
  Auton2.DriveStraight(19,40,100,15,true,timeLim,forceBreak,14);
  x = 150;
  Assistant.intakeFwd();
  Auton2.DriveStraight(17,13,100,15,true,timeLim,forceBreak,14); //17,15

  maxRoll = 0;
  rollIntegral = 0;
  emaRoll = 0;
  Auton2.DriveStraight(50,10,70,15,true,barrierCrossBreak);
  maxRoll = 0;
  rollIntegral = 0;
  emaRoll = 0;
  //wait(250,msec);
  Auton2.DriveStraight(40,10,63,15,true,barrierCrossBreak);
  /*Auton2.Output(20,20);
  wait(50,msec);
  Auton2.Output(-20,-20);
  wait(50,msec);
  theMCL.setX(92.5); // 96.5
  theMCL.setY();
  wait(50,msec);
  x = 150;
  Auton2.DriveStraight(13,5,100,15,true,timeLim);*/
  Auton2.DriveStraight(60,5,40,15,true,collisionBreak);
  wait(80,msec);
  theMCL.setX(107); // ???
  theMCL.setY(135.5); 
  Assistant.intakeStop();
  x = 200;
  Auton2.DriveArc2(87,112,true,100,15,timeLim); //91.5,115

  x = 200;
  Assistant.intakeFwd();
  Auton2.DriveStraight(10,315,70,15,true);
  Auton2.DriveStraight(12,270,30,15,true,__null,stopIntake,2); //10
  x = 100;
  if(fabs(theMCL.getX()-theMCL.getY()) >= 1) {
    Auton2.DriveStraight((-theMCL.getX()+theMCL.getY()) * 1.5,270,30,5,true,timeLim,forceBreak,-theMCL.getX()+theMCL.getY());
  }
  Auton2.RotateTo(45);
  wait(50,msec);
  //Auton2.DriveArc2(98,94,true,100,15,timeLim);
  //Auton2.RotateTo(35);
  //wait(250,msec);
  x = 100;
  Auton2.DriveStraight(-19.5,45,60,15,true,timeLim);
  //Auton2.DriveArc2(82,82,false,100,15,timeLim);
  Auton2.Output(-15,-15);
  wait(400,msec);
  scoreMid();
  Assistant.setCounter(50);
  wait(1000,msec);
  Auton2.Output(-5,-5);
  wait(1000,msec);
  Assistant.resetTrapdoor();
  Assistant.trapdoorScore();
  Auton2.Output(15,15);
  wait(100,msec);
  Auton2.Output(-15,-15);
  wait(150,msec);
  Assistant.trapdoorScore();

  Auton2.DriveStraight(49,45,100,15,true,__null,runLoader,8);


  
  // pt 2 ends at mid goal scoring
  // pt 3 ends at 3rd long goal scoring


  /*Auton.Init(64,7,180); //15.375,180);
  runLoader();
  Wing.set(true);
  Assistant.intakeFwd();
  Auton.DriveStraight(-4.5,180,70,15,true);
  x = 180;//150;//120;
  Auton.DriveStraight(50,180,42,42,true,timeLim,runLoader,3);
  x = 50;
  runLoader();
  Auton.DriveStraight(-3.5,180,60,15,true,timeLim);
  x = 100;
  Auton.DriveStraight(50,180,40,40,true,timeLim,runLoader,3);
  Auton.Output(40,40);
  wait(400,msec);
  Auton.Output(25,25);
  wait(600,msec);
  
  x = 50;
  Auton.DriveStraight(-10,180,70,20,true,timeLim);
  Auton.Output(-20,-20);
  wait(400,msec);
  Assistant.intakeStop();
  wait(450,msec);
  //theTracker.set(55.5,Distance.objectDistance(inches) + theMCL.getSensorY() + 0.5); // FIX
  theMCL.Start();

  Loader.set(false);
  Auton.DriveStraight(18.3,120,100,15,true); //8, 140
  Auton.RotateTo(83); //60
  Auton.DriveStraight(25,83,100,15,true,__null,runIntake,22);//20
  Assistant.intakeStop();
  //Auton.DriveStraight(5,83,100,15,true);
  Loader.set(true);
  Auton.RotateTo(225);
  x = 175;
  Auton.DriveStraight(-20.5,225,100,15,true,timeLim,forceBreak,21.5);
  Auton.Output(-15,-15);
  wait(250,msec);
  scoreMid();
  wait(2100,msec);
  Assistant.resetTrapdoor();
  Assistant.trapdoorScore();
  wait(120,msec);
  Auton.DriveStraight(17.5,223,100,15,true);
  Assistant.resetTrapdoor();

  // how to avoid balls making this get stuck?
  Assistant.intakeStop();
  Auton.DriveStraight(39.8,227,100,15,true,__null,runIntake,5); // 39.5

  Auton.RotateTo(270);
  matchLoadMacro();
  Auton.DriveStraight(-6,270,100,15,true,__null,runLoader,3);

  // sequence can be sped up significantly
  Assistant.intakeStop();
  //Auton.RotateTo(140);
  x = 160;
  Auton.DriveStraight(21,135,100,15,true,timeLim,forceBreak,17.7);
  //Auton.RotateTo(90);
  std::cout<<theTracker.getRotation()<<std::endl;
  x = 300;
  Auton.DriveStraight(67,90,100,15,true,timeLim,forceBreak,64);
  std::cout<<theTracker.getRotation()<<std::endl;
  Auton.DriveStraight(15,65,100,15,true);
  wait(100,msec);
  std::cout<<"Pre-MCL set values: " << theTracker.getX()<<", "<<theTracker.getY()<<", "<<theMCL.getX()<<", "<<theMCL.getY()<<std::endl;
  theMCL.setTrackerToMCL();
  wait(200,msec);
  std::cout<<"Final coords: " << theTracker.getX()<<", "<<theTracker.getY()<<", "<<theMCL.getX()<<", "<<theMCL.getY()<<std::endl;
  Auton.Goto(23.5,theTracker.getY());
  Auton.RotateTo(90);

  wait(100,msec); //stabilize
  // theMCL.setX(Distance.objectDistance(inches) + theMCL.getSensorY() + 0.5); // FIX
  wait(200,msec);
  x = 100;
  Auton.DriveStraight(-13,90-(theMCL.getX(true)-24)*5,50,15,true,timeLim); // correction since the two turns before this seem to offset us; i.e. if x > 24, aim <90 so that driving backwards puts you closer to 24
  Auton.Output(-10,-10);
  Assistant.trapdoorScore();
  wait(2100,msec); //1800
  Assistant.resetTrapdoor();

  x = 200;
  Auton.DriveStraight(16.3,90+(theMCL.getX(true)-24)*2,100,15,true,timeLim);
  matchLoadMacro();
  x = 200;
  Auton.DriveStraight(-26,90-(theMCL.getX(true)-24)*3,100,15,true,timeLim,runLoader,3);

  Assistant.intakeStop();
  Auton.Output(-15,-15);
  wait(300,msec);
  Assistant.trapdoorScore();
  wait(2400,msec);
  theMCL.setTrackerToMCL();
  wait(100,msec);

  Auton.DriveStraight(14,90,80,15,true);
  Auton.RotateTo(180);
  wait(100,msec);
  std::cout<<theTracker.getRotation()<<std::endl;
  Auton.DriveStraight(-95,180,100,15,true);
  std::cout<<theTracker.getRotation()<<std::endl;
  
  Auton.Output(-10,-10);
  wait(300,msec);
  Auton.StopMotors();
  wait(200,msec);
  std::cout<<"Pre-MCL set values: " << theTracker.getX()<<", "<<theTracker.getY()<<", "<<theMCL.getX()<<", "<<theMCL.getY()<<std::endl;
  theMCL.setTrackerToMCL();
  Auton.DriveStraight(120-theMCL.getX(true),180,100,15,true);
  Auton.RotateTo(90);
  runLoader();
  Assistant.resetTrapdoor();
  x = 100;
  Auton.DriveStraight(16,90+(theMCL.getX(true)-120)*1,100,15,true,timeLim);
  matchLoadMacro();
  Auton.DriveStraight(-15,90,80,15,true);
  
  Assistant.intakeStop();
  Loader.set(false);
  x = 150;
  Auton.DriveStraight(16,310,100,15,true,timeLim,forceBreak,14);
  std::cout<<theTracker.getRotation()<<std::endl;
  x = 300;
  Auton.DriveStraight(57,270,100,15,true,timeLim,forceBreak,55);
  std::cout<<theTracker.getRotation()<<std::endl;
  Auton.DriveStraight(15,245,100,15,true);
  wait(100,msec);
  std::cout<<"Pre-MCL set values: " << theTracker.getX()<<", "<<theTracker.getY()<<", "<<theMCL.getX()<<", "<<theMCL.getY()<<std::endl;
  theMCL.setTrackerToMCL();
  wait(200,msec);
  std::cout<<"Coords: " << theTracker.getX()<<", "<<theTracker.getY()<<", "<<theMCL.getX()<<", "<<theMCL.getY()<<std::endl;
  Auton.Goto(121,theTracker.getY());
  Auton.RotateTo(270);
  Auton.Output(-25,-25);
  Assistant.trapdoorScore();
  wait(400,msec);
  x = 100;
  std::cout<<theMCL.getX(true)<<std::endl;
  Auton.DriveStraight(-18,270+(theMCL.getX(true)-121.2)*2,50,15,true,timeLim);
  wait(1800,msec);
  Assistant.resetTrapdoor();
  Assistant.intakeStop();
  

  Assistant.intakeStop();
  Auton.DriveStraight(21,260,80,15,true);
  Auton.DriveStraight(10,215,100,15,true);
  x = 200;
  Auton.DriveStraight(36,180,90,15,true,timeLim);

  std::cout<<"Final coords: " << theTracker.getX()<<", "<<theTracker.getY()<<", "<<theMCL.getX()<<", "<<theMCL.getY()<<std::endl;*/
  while(true) {
    wait(1000,msec);
  }
}

void test() {
  Auton2.Init(59,24.5,90);
  Assistant.intakeFwd();
  x = 150;
  Auton2.DriveStraight(26.5,125,90,15,true,timeLim); // 25.9 aiaiai
  wait(100,msec);
  Auton2.RotateTo(225);
  x = 150;
  Auton2.DriveStraight(-21,225,80,15,true,timeLim);

  // score mid goal
  Auton.Output(-15,-15);
  wait(250,msec);
  scoreMid();
  Assistant.setCounter(50);
  wait(750,msec);
  Assistant.resetTrapdoor();
  Assistant.trapdoorScore();
  wait(120,msec);
  Auton2.DriveStraight(48.7,220,100,15,true);
  x = 100;
  Loader.set(true);
  wait(800,msec);
  Auton2.DriveStraight(10,270,100,15,true,timeLim);
  matchLoadMacro();

  // drive corridor
  Auton2.DriveStraight(-6,270,100,15,true,__null,runLoader,3);
  Assistant.intakeStop();
  x = 160;
  Auton2.DriveStraight(21,135,100,15,true,timeLim,forceBreak,17);
  x = 300;
  Auton2.DriveArc2(11,theMCL.getY()+58,true,100,15,timeLim,forceBreak,54);
  //Auton2.DriveStraight(66,88,100,15,true,timeLim,forceBreak,60);
  x = 80;
  Auton2.DriveStraight(13,76,100,15,true,timeLim,forceBreak,11);
  x = 80;
  Auton2.DriveStraight(7,58,80,15,false,timeLim,forceBreak,5);
  x = 100;
  Auton2.DriveArc2(24.2,115,true,100,15,timeLim); //here too
  Auton2.RotateTo(90);
  Auton2.DriveStraight(-11,90,100,15,true);
  Auton2.Output(-15,-15);
  wait(300,msec);
  Assistant.trapdoorScore();
  wait(2400,msec);
  Assistant.resetTrapdoor();

  x = 100;
  Loader.set(true);
  wait(200,msec);
  Auton2.DriveArc2(24.2,118.8,true,100,15,timeLim); // 24.3 to acc for wall being out?
  Assistant.intakeStop();
  Assistant.intakeFwd();
  matchLoadMacro();
  wait(100,msec);
  x = 50;
  Auton2.DriveStraight(-6,90,100,15,true,timeLim,forceBreak,3);
  x = 100;
  Auton2.DriveArc2(24.2,theMCL.getY()-15,false,100,15,timeLim);
  x = 75;
  Auton2.DriveStraight(-8,90,100,15,true,timeLim,forceBreak,7);
  Assistant.intakeStop();
  Auton2.Output(-20,-20);
  wait(400,msec);
  Assistant.trapdoorScore();
  wait(2400,msec);
  Assistant.resetTrapdoor();
  runLoader();
  x = 100;
  Assistant.intakeStop();
  Auton2.DriveStraight(6,80,80,15,true,timeLim,forceBreak,5);

  Auton2.RotateTo(0);
  Auton2.DriveStraight(95,0,100,15,true);
  Auton2.RotateTo(90);
  x = 100;
  Loader.set(true);
  wait(50,msec);
  theMCL.setX(144-(DistanceRight.getDistance()-DistanceRight.dy()+0.5));
  x = 100;
  Assistant.intakeFwd();
  Auton2.DriveArc2(120,129,true,100,15,timeLim);
  //Auton2.DriveStraight(10,90,100,15,true,timeLim);
  matchLoadMacro();
  Auton2.DriveStraight(-6,90,100,15,true,__null,runLoader,3);
  Auton2.DriveArc2(138,theMCL.getY()-40,true,100,15,timeLim,forceBreak,35);
  x = 80;
  Auton2.DriveStraight(35,262,100,15,true,timeLim,forceBreak,32); // corridor
  x = 80;
  Auton2.DriveStraight(7,242,80,15,false,timeLim,forceBreak,5);
  x = 100;
  Auton2.DriveArc2(120,28,true,100,15,timeLim);
  Auton2.RotateTo(270);
  wait(50,msec);
  theMCL.setX(144-(DistanceLeft.getDistance()+DistanceLeft.dy()+0.5));
  wait(50,msec);
  Auton2.DriveArc2(120.2,38,false,100,15,timeLim);
  x = 30;
  Auton2.DriveStraight(-50,270,30,30,true,timeLim);
  Assistant.trapdoorScore();
  Auton2.Output(-15,-15);
  runLoader();
  wait(2400,msec);
  Assistant.resetTrapdoor();
  x = 75;
  Auton2.DriveArc2(120.2,15,true,100,15,timeLim);
  x = 20;
  Auton2.DriveStraight(50,270,20,20,true,timeLim);
  matchLoadMacro();

  Auton2.DriveArc2(120.3,38,false,100,15,timeLim);
  wait(50,msec);
  x = 30;
  Auton2.DriveStraight(-50,270,30,30,true,timeLim);
  Assistant.trapdoorScore();
  Auton2.Output(-15,-15);
  wait(2400,msec);
  Assistant.resetTrapdoor();
  Loader.set(false);
  Assistant.intakeStop();
  Auton2.DriveStraight(5,260,80,15,true,timeLim,forceBreak,3);
  x = 150;
  Auton2.DriveStraight(20,240,80,15,true,timeLim,forceBreak,15);
  x = 150;
  Auton2.DriveStraight(19,220,100,15,true,timeLim,forceBreak,14);
  x = 150;
  Assistant.intakeFwd();
  Auton2.DriveStraight(17,193,100,15,true,timeLim,forceBreak,14); //17,15

  maxRoll = 0;
  rollIntegral = 0;
  emaRoll = 0;
  Auton2.DriveStraight(50,190,70,15,true,barrierCrossBreak);
  Assistant.trapdoorScore();
  Assistant.intakeStop();
  Assistant.intakeFwd();
  Loader.set(false);


  /*while(Inertial.isCalibrating()) {
    wait(50,msec);
  }
  Auton2.Init(59,24.5,90);
  wait(500,msec);
  x = 300;
  //Auton2.DriveArc2(48,48);
  Auton2.DriveStraight(24,90,100,10,true);
  Auton2.DriveStraight(-12,90,100,10,true);
  Auton2.DriveStraight(12,135,100,15,true);
  /*x = 300;
  Auton2.DriveStraight(-1.5,90,30,15,true,timeLim);
  x = 300;
  Auton2.DriveStraight(10,90,30,15,true,timeLim);*/
  //std::cout<<"done"<<std::endl;
  
  
  /*auto start = std::chrono::high_resolution_clock::now();
  Auton.RotateTo(0);
  Auton.RotateTo(30);
  Auton.RotateTo(90);
  auto end = std::chrono::high_resolution_clock::now();
  auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

  std::cout << (duration.count()) << " milliseconds" << std::endl;*/

  /*auto start = std::chrono::high_resolution_clock::now();

  Auton.DriveStraight(24);
  wait(500,msec);
  Auton.DriveStraight(-24);
  wait(500,msec);
  Auton.DriveStraight(5);
  wait(500,msec);
  Auton.DriveStraight(-5);

  Auton.RotateTo(0);
  //wait(500,msec);
  Auton.RotateTo(90);
  //wait(500,msec);
  Auton.RotateTo(75);
  //wait(500,msec);
  Auton.RotateTo(90);

  auto end = std::chrono::high_resolution_clock::now();
  auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

  std::cout << "Average: " << (duration.count() - 1500) / 4.0 << " milliseconds" << std::endl;*/

  /*LeftDrive.resetPosition();
  RightDrive.resetPosition();
  LeftDrive.spin(forward,12,vex::voltageUnits::volt);
  RightDrive.spin(forward,12,vex::voltageUnits::volt);
  vex::task::sleep(2000);
  LeftDrive.stop();
  RightDrive.stop();
  vex::task::sleep(2000);
  std::cout<<"LeftDrive: "<<LeftDrive.position(degrees)<<std::endl;
  std::cout<<"RightDrive: "<<RightDrive.position(degrees)<<std::endl;
  LeftDrive.resetPosition();
  LeftDriveMotorA.spin(forward,12,vex::voltageUnits::volt);
  RightDrive.resetPosition();
  RightDriveMotorA.spin(forward,12,vex::voltageUnits::volt);
  vex::task::sleep(2000);
  LeftDriveMotorA.stop();
  RightDriveMotorA.stop();
  vex::task::sleep(2000);
  std::cout<<"LeftDriveA: "<<LeftDriveMotorA.position(degrees)<<std::endl;
  std::cout<<"RightDriveA: "<<RightDriveMotorA.position(degrees)<<std::endl;
  
  LeftDrive.resetPosition();
  LeftDriveMotorB.spin(forward,12,vex::voltageUnits::volt);
  RightDrive.resetPosition();
  RightDriveMotorB.spin(forward,12,vex::voltageUnits::volt);
  vex::task::sleep(2000);
  LeftDriveMotorB.stop();
  RightDriveMotorB.stop();
  vex::task::sleep(2000);
  std::cout<<"LeftDriveB: "<<LeftDriveMotorB.position(degrees)<<std::endl;
  std::cout<<"RightDriveB: "<<RightDriveMotorB.position(degrees)<<std::endl;*/

  /*LeftDrive.resetPosition();
  LeftDriveMotorC.spin(forward,12,vex::voltageUnits::volt);
  RightDrive.resetPosition();
  RightDriveMotorC.spin(forward,12,vex::voltageUnits::volt);
  vex::task::sleep(2000);
  LeftDriveMotorC.stop();
  RightDriveMotorC.stop();
  vex::task::sleep(2000);
  std::cout<<"LeftDriveC: "<<LeftDriveMotorC.position(degrees)<<std::endl;
  std::cout<<"RightDriveC: "<<RightDriveMotorC.position(degrees)<<std::endl; */
  
  /*Auton.Init(0,0,180);
  Auton.DriveStraight(24,361,100,15,false,trackDist);
  wait(500,msec);
  std::cout<<getTrackedDist()<<std::endl;*/

  //Auton.DriveArc(24,24);
  //Auton.RotateTo(90);
  //Auton.DriveArc(24,48);

  while(true) {
    wait(1000,msec);
  }
}