#include "vex.h"
#include "iostream"
#include "MCLController.h"
#include "constants.h"

using namespace std;
using namespace vex;

//consts
const double Degree2Arc = PI / 180.0;

//driveStraight
PID dsPID2 = PID(6.1, 1, 0.15, 5); // 6.7, 1, 0.15
PID aePID2 = PID(1.1, 0.22, 0.09, 15);
BreakTimer dsSmall2 = BreakTimer(0.3, 0.1);
BreakTimer dsLarge2 = BreakTimer(1.5, 0.5);

//rotateTo
PID rtPID2 = PID(2.6, 30, 0.07, 10); //2.6, 30, 0.07, 10 -> 2000
PID rePID2 = PID(75.0, 20.0, 0); // for adjusting drivetrain speeds
BreakTimer rtSmall2 = BreakTimer(0.5, 0.1);
BreakTimer rtLarge2 = BreakTimer(1, 0.3);

//driveArc
PID daPID2 = PID(dsPID2.get('p'), dsPID2.get('i'), dsPID2.get('d')); //move PID - remember it's in inches, not degrees
PID arPID2 = PID(3.5, 5, 0.175, 10); //rotate PID, also used in anglimit

MCLController::MCLController(motor_group & LeftDrive, motor_group & RightDrive, Tracker & theTracker, MCL & theMCL): m_LeftDrive(LeftDrive), m_RightDrive(RightDrive), m_Tracker(theTracker), m_MCL(theMCL) {
  task event_routine(EventHandlingRoutine, this, 12);
}

void MCLController::AddEvent(Event evt) {
  SingleLock sl(m_csEvent);
  m_lstEvent.push_back(evt);
}

Event MCLController::GetEvent() {
  SingleLock sl(m_csEvent);

  if (m_lstEvent.empty())
    return NULL;

  Event evt = m_lstEvent.front();
  m_lstEvent.pop_front();
  return evt;
}

int MCLController::EventHandlingRoutine(void * pVoid) {
  MCLController * pThis = (MCLController * ) pVoid;
  while (true) {
    Event evt = pThis -> GetEvent();
    if (evt != NULL) {
      ( * evt)(); // call the event
    } else {
      task::sleep(5); // take a break
    }
  }
  return 0;
}

void MCLController::Goto(double X, double Y, double AngleCalibrate, bool Forward, Trigger StopTrigger, Event positionEvent, double EventAngle, Event StraightMovingEvent, double EventDistance) {
  
  std::cout << "Starting GoTo; Target: " << X << ", " << Y << std::endl;
  
  // first step : rotate
  double x = m_MCL.getX();
  double y = m_MCL.getY();
  double a = m_Tracker.getHeading();
  double dx = X - x;
  double dy = Y - y;
  StopMotors();

  double arfa = (fabs(dx) < 1.0e-6 && fabs(dy) > 0.01 ? (dy > 0 ? PI / 2 : -PI / 2) : (dx > 0 ? atan(dy / dx) : atan(dy / dx) + PI)) / Degree2Arc;

  if (!Forward) arfa += 180;
  double delta = arfa < a ? 360 : -360;
  while (fabs(arfa - a) > 180) arfa += delta;

  RotateTo(arfa + AngleCalibrate, __null, positionEvent, EventAngle);

  // second step : MoveStraight
  x = m_MCL.getX();
  y = m_MCL.getY();
  dx = X - x;
  dy = Y - y;
  delta = sqrt(dx * dx + dy * dy);

  DriveStraight((Forward ? delta : -delta), arfa + AngleCalibrate, 100, 20, false, StopTrigger, StraightMovingEvent, EventDistance);
}

void MCLController::RotateTo(double TargetAngle, Trigger StopTrigger, Event positionEvent /*=NULL*/ , double EventAngle /*= 0*/ ) {
  double angle = m_Tracker.getHeading();
  if (fabs(TargetAngle - angle) < 0.3) { // Don't rotate if less than 0.3 degree
    std::cout << "RotateTo Skipped (Low Error)" << std::endl;
    return;
  }
  
  std::cout << "Starting RotateTo; TargetAngle: " << TargetAngle << ", Current Angle: " << angle << std::endl;
  
  double error = m_Tracker.angleError(TargetAngle);
  double lastError = error;

  rtPID2.start(error);
  double rateError = 0;
  double startSum = (m_LeftDrive.position(degrees) + m_RightDrive.position(degrees)) * degreesToInches;
  rePID2.start(rateError);

  rtSmall2.reset();
  rtLarge2.reset();
  
  bool eventHasTriggered = false;

  while (!rtSmall2.update(error) && !rtLarge2.update(error)) {

    if(fabs(m_Tracker.getHeading() - EventAngle) < 10 && !eventHasTriggered && positionEvent != NULL) {
      positionEvent();
      eventHasTriggered = true;
      std::cout<<"RotatingEvent"<<std::endl;
    }

    error = m_Tracker.angleError(TargetAngle);
    double rateError = (m_LeftDrive.position(degrees) + m_RightDrive.position(degrees)) * degreesToInches - startSum;
    //std::cout<<rateError<<std::endl;

    if(error * lastError <= 0) { //reset integral if past target
      rtPID2.start(error);
    }

    if(StopTrigger != NULL) {
      if(StopTrigger()) {
        std::cout<<"Stop Trigger; ";
        break;
      }
    }
    
    double a = range(rePID2.calculate(rateError));
    if(error < 10) {
      a = 0;
    }
    double speed = range(rtPID2.calculate(error), 10);
    Output(-speed-a, speed-a);
    lastError = error;
    vex::task::sleep(10);
  }

  std::cout << "RotateTo done; x: " << m_MCL.getX() << " y: " << m_MCL.getY() << " Error: " << m_Tracker.angleError(TargetAngle) << std::endl;
  StopMotors();
}

void MCLController::DriveStraight(double inches, double targetHeading, double maxSpeed, double minSpeed, bool angLimit, Trigger StopTrigger, Event StraightMovingEvent, double EventDistance) {

  double startX = m_MCL.getX();
  double startY = m_MCL.getY();
  if (targetHeading == 361) {
    targetHeading = m_Tracker.getHeading();
  }

  double dx = cos(targetHeading * PI / 180.0);
  double dy = sin(targetHeading * PI / 180.0);
  double lineX = startX + dx * inches; // line eq = (x - lineX)*dx + (y - lineY)*dy = 0
  double lineY = startY + dy * inches;

  std::cout << "Starting DriveStraight; Dist: " << inches << ", Heading: " << targetHeading << std::endl;
  std::cout<<"line: "<<lineX<<" "<<lineY<<" "<<dx<<" "<<dy<<std::endl;
  //errors
  double headingError = m_Tracker.angleError(targetHeading);
  double error = inches;
  dsPID2.start(error);
  aePID2.start(headingError);
  arPID2.start(headingError);

  dsSmall2.reset();
  dsLarge2.reset();

  double eventDistanceToTarget = fabs(inches) - EventDistance;
  bool eventHasTriggered = (StraightMovingEvent == NULL);
  //while loop until close enough to target
  while (!dsSmall2.update(error) && !dsLarge2.update(error)) {
    //update errors
    double currX = m_MCL.getX();
    double currY = m_MCL.getY();
    /*error = fabs(inches) - sqrt((currX - startX) * (currX - startX) + (currY - startY) * (currY - startY));
    if(inches < 0) {
      error *= -1;
    }*/
    error = -dx*(currX - lineX) - dy*(currY - lineY);
    headingError = m_Tracker.angleError(targetHeading);

    //calculate overall
    double out = dsPID2.calculate(error);
    out = range(out, minSpeed, maxSpeed);

    //calculate a
    double a = aePID2.calculate(headingError);
    a = range(a, 0, maxSpeed);

    //angLimit
    if(angLimit) {
      a = arPID2.calculate(headingError);
      a = range(a, 0, maxSpeed);
      out *= pow(cos(fmin(fabs(headingError), 90.0) / 180.0 * PI), 2); // should change to after out capping?
    }

    //call StopTrigger
    if(StopTrigger != NULL) {
      if(StopTrigger()) {
        std::cout<<"Stop Trigger; ";
        break;
      }
    }

    //call StraightMovingEvent
    if(fabs(error) < eventDistanceToTarget && !eventHasTriggered) {
      StraightMovingEvent();
      eventHasTriggered = true;
      std::cout<<error<<", StraightMovingEvent"<<std::endl;
    }

    if(targetHeading==222){std::cout<<"d: "<<error<<" "<<out<<", coords: "<<currX<<" "<<currY<<std::endl;}
    //output 
    Output(out - a, out + a);

    //wait
    vex::task::sleep(10);
  }

  std::cout <<"driveStraight done; x: " << m_MCL.getX() << " y: " << m_MCL.getY() << std::endl;
  if(minSpeed == maxSpeed) {Output(minSpeed,minSpeed);return;}
  StopMotors();
}

void MCLController::DriveArc(double X, double Y, bool Forward, double maxSpeed, double minSpeed, Trigger StopTrigger, Event positionEvent, double EventAngle, Event StraightMovingEvent, double EventDistance) {
  std::cout << "Starting DriveArc; Target: " << X << ", " << Y << std::endl;
  double dx = X - m_MCL.getX();
  double dy = Y - m_MCL.getY();
  if(dx == 0 && dy == 0) {return;}


  //errors
  double targetHeading = atan2(dy, dx) * 180 / PI + (1 - Forward) * 180;
  targetHeading += (targetHeading < 0) * 360;
  double headingError = m_Tracker.angleError(targetHeading);

  double error = sqrt(dx*dx+dy*dy) * (Forward * 2 - 1);
  double lastError = error;
  daPID2.start(error);
  arPID2.start(headingError);
  double eventDistFromEnd = error - EventDistance;

  //while loop until close enough to target
  while (fabs(error) > 0.2) {
    //update errors
    dx = X - m_MCL.getX();
    dy = Y - m_MCL.getY();
    error = sqrt(dx*dx+dy*dy) * (Forward * 2 - 1);
    targetHeading = atan2(dy, dx) * 180 / PI + (1 - Forward) * 180;
    targetHeading += (targetHeading < 0) * 360;
    headingError = m_Tracker.angleError(targetHeading);

    //calculate a
    double a = arPID2.calculate(headingError);
    a = range(a, 0, maxSpeed);
    //calculate overall
    double out = daPID2.calculate(error);

    if(fabs(headingError) < fmax(6,0.25*error)) {
      DriveStraight(error,targetHeading,maxSpeed,minSpeed,true,StopTrigger,StraightMovingEvent,error-eventDistFromEnd);
      break;
    }
    
    out = range(out, minSpeed, maxSpeed);
    out *= cos(fmin(fabs(headingError),90.0) / 180.0 * PI);
    //output
    Output(out - a, out + a);
    //update lastErrors
    lastError = error;

    //wait
    vex::task::sleep(10);
  }
  std::cout << "driveArc done; x: " << m_MCL.getX() << " y: " << m_MCL.getY() << std::endl;
  StopMotors();
}

void MCLController::DriveArc2(double X, double Y, bool Forward, double maxSpeed, double minSpeed, Trigger StopTrigger, Event StraightMovingEvent, double EventDistance) {
  std::cout << "Starting DriveArc2; Target: " << X << ", " << Y << std::endl;
  
  double startX = m_MCL.getX();
  double startY = m_MCL.getY();

  // this dx and dy is from bot to target, dx and dy in loop are bot vs starting pos
  double dx = X - startX;
  double dy = Y - startY;
  if(dx == 0 && dy == 0) {return;}

  //errors
  double targetHeading = atan2(dy, dx) * 180 / PI + (1 - Forward) * 180;
  targetHeading += (targetHeading < 0) * 360;
  double headingError = m_Tracker.angleError(targetHeading);


  double error = sqrt(dx*dx+dy*dy) * (Forward * 2 - 1);
  double lastError = error;
  daPID2.start(error);
  arPID2.start(headingError);

  dsSmall2.reset();
  dsLarge2.reset();

  double commandHeading = targetHeading;
  double initialDistance = error;

  double eventDistToTarget = error - EventDistance;
  bool eventHasTriggered = false;

  //while loop until close enough to target
  while (!dsSmall2.update(error) && !dsLarge2.update(error)) {
    //update errors
    double currX = m_MCL.getX();
    double currY = m_MCL.getY();

    dx = startX - currX;
    dy = startY - currY;
    error = (fabs(initialDistance) - sqrt(dx*dx+dy*dy)) * (Forward * 2 - 1);

    targetHeading = atan2(Y - currY, X - currX) * 180 / PI + (1 - Forward) * 180;
    if(targetHeading < 0) targetHeading += 360;
    if(targetHeading >= 360) targetHeading -= 360;
    double delta = targetHeading - commandHeading;
    if(delta > 180) delta -= 360;
    if(delta < -180) delta += 360;
    double maxStep = fabs(error) * 1.5 * 0.01; // adjust
    if(delta > maxStep) delta = maxStep;
    if(delta < -maxStep) delta = -maxStep;
    commandHeading += delta;
    if(commandHeading < 0) commandHeading += 360;
    if(commandHeading >= 360) commandHeading -= 360;
    targetHeading = commandHeading;
    targetHeading += (targetHeading < 0) * 360;
    headingError = m_Tracker.angleError(targetHeading);

    
    //calculate a
    double a = arPID2.calculate(headingError);
    a = range(a, 0, maxSpeed);
    //calculate overall
    double out = daPID2.calculate(error);
    out = range(out, minSpeed, maxSpeed);
    out *= cos(fmin(fabs(headingError),90.0) / 180.0 * PI);

    /*if(fabs(headingError) < fmax(6,0.25*error)) {
      DriveStraight(error,targetHeading,maxSpeed,minSpeed,true,StopTrigger,StraightMovingEvent,error-eventDistFromEnd);
      break;
    }*/

    //call StopTrigger
    if(StopTrigger != NULL) {
      if(StopTrigger()) {
        std::cout<<"Stop Trigger; ";
        break;
      }
    }

    //call StraightMovingEvent
    if(fabs(error) < eventDistToTarget && !eventHasTriggered && StraightMovingEvent != NULL) {
      StraightMovingEvent();
      eventHasTriggered = true;
      std::cout<<error<<", StraightMovingEvent"<<std::endl;
    }
    
    //std::cout<<"pos: "<<currX<<", "<<currY<<", targetHeading: "<<targetHeading<<", outs: "<<out<<", "<<a<<std::endl;
    
    //output
    Output(out - a, out + a);
    //update lastErrors
    lastError = error;

    //wait
    vex::task::sleep(10);
  }
  std::cout << "driveArc2 done; x: " << m_MCL.getX() << " y: " << m_MCL.getY() << std::endl;
  StopMotors();
}

bool firstLeft = true; //alternate running left & right first
void MCLController::Output(double leftPct, double rightPct) {
  //checking if spinning forwards or backwards
  directionType left = vex::forward;
  directionType right = vex::forward;
  if (leftPct < 0) {
    leftPct *= -1;
    left = reverse;
  }
  if (rightPct < 0) {
    rightPct *= -1;
    right = reverse;
  }
  firstLeft = !firstLeft;
  if (firstLeft) {
    LeftDrive.spin(left, leftPct * 3 / 25.0, vex::voltageUnits::volt);
    RightDrive.spin(right, rightPct * 3 / 25.0, vex::voltageUnits::volt);
  } else {
    RightDrive.spin(right, rightPct * 3 / 25.0, vex::voltageUnits::volt);
    LeftDrive.spin(left, leftPct * 3 / 25.0, vex::voltageUnits::volt);
  }
}

void MCLController::StopMotors() {
  m_LeftDrive.spin(vex::directionType::fwd, 0, vex::voltageUnits::volt);
  m_RightDrive.spin(vex::directionType::fwd, 0, vex::voltageUnits::volt);

  m_LeftDrive.stop(hold);
  m_RightDrive.stop(hold);
}